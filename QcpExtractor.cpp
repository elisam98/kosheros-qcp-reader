/*
 * Lets Android play .qcp audio (QCELP-13). Verizon converts the audio of picture messages to this
 * format, and Android itself has nothing that reads it. The speech is decoded here, so the rest of
 * the system sees plain 16-bit audio.
 *
 * Copyright (C) 2026 SafeTelecom
 * SPDX-License-Identifier: Apache-2.0
 */
#define LOG_TAG "QcpExtractor"
#include <utils/Log.h>

#include <media/MediaExtractorPluginApi.h>
#include <media/MediaExtractorPluginHelper.h>
#include <media/NdkMediaFormat.h>
#include <system/audio.h>

#include <algorithm>
#include <memory>

#include "QcpFile.h"
#include "QcpPlayer.h"

namespace android {

using kosheros::QcpFile;
using kosheros::QcpPlayer;

namespace {

constexpr size_t kFramesPerBuffer = 8;
constexpr size_t kBytesPerFrame = QCELP_SAMPLES_PER_FRAME * sizeof(int16_t);
constexpr size_t kBufferSize = kFramesPerBuffer * kBytesPerFrame;

class QcpTrack : public MediaTrackHelper {
public:
    explicit QcpTrack(std::shared_ptr<const QcpFile> file) : mFile(file), mPlayer(file) {}

    media_status_t start() override {
        if (mStarted || !mPlayer.ready() || !mBufferGroup->init(4 /* buffers */, kBufferSize)) {
            return AMEDIA_ERROR_UNKNOWN;
        }
        mPlayer.seekToFrame(0);
        mStarted = true;
        return AMEDIA_OK;
    }

    media_status_t stop() override {
        mStarted = false;
        return AMEDIA_OK;
    }

    media_status_t getFormat(AMediaFormat *meta) override {
        describe(*mFile, meta);
        AMediaFormat_setInt32(meta, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, kBufferSize);
        return AMEDIA_OK;
    }

    media_status_t read(MediaBufferHelper **out, const ReadOptions *options) override {
        *out = nullptr;
        if (!mStarted) {
            return AMEDIA_ERROR_UNKNOWN;
        }
        if (options != nullptr && options->getNonBlocking() && !mBufferGroup->has_buffers()) {
            return AMEDIA_ERROR_WOULD_BLOCK;
        }

        int64_t seekTimeUs;
        ReadOptions::SeekMode mode;
        if (options != nullptr && options->getSeekTo(&seekTimeUs, &mode)) {
            seekTimeUs = std::clamp(seekTimeUs, static_cast<int64_t>(0), mFile->durationUs());
            mPlayer.seekToFrame(static_cast<size_t>(seekTimeUs / QcpFile::kFrameDurationUs));
        }

        if (mPlayer.position() >= mFile->frameCount()) {
            return AMEDIA_ERROR_END_OF_STREAM;
        }

        MediaBufferHelper *buffer = nullptr;
        const media_status_t err = mBufferGroup->acquire_buffer(&buffer);
        if (err != AMEDIA_OK) {
            return err;
        }
        if (buffer == nullptr) {
            return AMEDIA_ERROR_UNKNOWN;
        }

        const int64_t timeUs =
                static_cast<int64_t>(mPlayer.position()) * QcpFile::kFrameDurationUs;
        const size_t room = std::min(buffer->size() / kBytesPerFrame, kFramesPerBuffer);
        const size_t frames = mPlayer.decode(static_cast<int16_t *>(buffer->data()), room);
        buffer->set_range(0, frames * kBytesPerFrame);

        AMediaFormat *meta = buffer->meta_data();
        AMediaFormat_setInt64(meta, AMEDIAFORMAT_KEY_TIME_US, timeUs);
        AMediaFormat_setInt32(meta, AMEDIAFORMAT_KEY_IS_SYNC_FRAME, 1);
        *out = buffer;
        return AMEDIA_OK;
    }

    bool supportsNonBlockingRead() override { return false; }

    static void describe(const QcpFile &file, AMediaFormat *meta) {
        AMediaFormat_clear(meta);
        AMediaFormat_setString(meta, AMEDIAFORMAT_KEY_MIME, "audio/raw");
        AMediaFormat_setInt32(meta, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 1);
        AMediaFormat_setInt32(meta, AMEDIAFORMAT_KEY_SAMPLE_RATE, QCELP_SAMPLE_RATE);
        AMediaFormat_setInt32(meta, AMEDIAFORMAT_KEY_BITS_PER_SAMPLE, 16);
        AMediaFormat_setInt32(meta, AMEDIAFORMAT_KEY_PCM_ENCODING, AUDIO_FORMAT_ENCODING_PCM_16);
        AMediaFormat_setInt64(meta, AMEDIAFORMAT_KEY_DURATION, file.durationUs());
    }

private:
    // AudioFormat.ENCODING_PCM_16BIT
    static constexpr int32_t AUDIO_FORMAT_ENCODING_PCM_16 = 2;

    std::shared_ptr<const QcpFile> mFile;
    QcpPlayer mPlayer;
    bool mStarted = false;
};

class QcpExtractor : public MediaExtractorPluginHelper {
public:
    explicit QcpExtractor(DataSourceHelper *source) {
        auto file = std::make_shared<QcpFile>();
        // Everything is read here, so the source is not needed afterwards.
        if (file->parse([source](int64_t offset, void *data, size_t size) -> int64_t {
                return source->readAt(offset, data, size);
            })) {
            mFile = std::move(file);
        }
        delete source;
    }

    size_t countTracks() override { return mFile != nullptr ? 1 : 0; }

    MediaTrackHelper *getTrack(size_t index) override {
        return mFile != nullptr && index == 0 ? new QcpTrack(mFile) : nullptr;
    }

    media_status_t getTrackMetaData(AMediaFormat *meta, size_t index, uint32_t /* flags */) override {
        if (mFile == nullptr || index != 0) {
            return AMEDIA_ERROR_UNKNOWN;
        }
        QcpTrack::describe(*mFile, meta);
        return AMEDIA_OK;
    }

    media_status_t getMetaData(AMediaFormat *meta) override {
        AMediaFormat_clear(meta);
        if (mFile != nullptr) {
            AMediaFormat_setString(meta, AMEDIAFORMAT_KEY_MIME, "audio/vnd.qcelp");
        }
        return AMEDIA_OK;
    }

    const char *name() override { return "QcpExtractor"; }

private:
    std::shared_ptr<const QcpFile> mFile;
};

CMediaExtractor *createExtractor(CDataSource *source, void *) {
    return wrap(new QcpExtractor(new DataSourceHelper(source)));
}

CreatorFunc sniff(CDataSource *source, float *confidence, void **, FreeMetaFunc *) {
    DataSourceHelper helper(source);
    uint8_t header[12];
    if (helper.readAt(0, header, sizeof(header)) != static_cast<ssize_t>(sizeof(header)) ||
        !QcpFile::looksLikeQcp(header)) {
        return nullptr;
    }
    if (QcpExtractor(new DataSourceHelper(source)).countTracks() == 0) {
        return nullptr;
    }
    *confidence = 0.5f;
    return createExtractor;
}

const char *kExtensions[] = {"qcp", nullptr};

}  // namespace

extern "C" {
// The only symbol that is exported.
__attribute__((visibility("default"))) ExtractorDef GETEXTRACTORDEF() {
    return {
            EXTRACTORDEF_VERSION,
            UUID("5b6e1c1d-0d5a-4f0e-9d3a-6c1f3f0b7a21"),
            1,  // version
            "QCP Extractor",
            {.v3 = {sniff, kExtensions}},
    };
}
}  // extern "C"

}  // namespace android
