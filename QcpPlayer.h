/*
 * Copyright (C) 2026 SafeTelecom
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef KOSHEROS_QCP_PLAYER_H
#define KOSHEROS_QCP_PLAYER_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <memory>

#include "QcpFile.h"
#include "qcelp_decoder.h"

namespace kosheros {

/** Decodes a QcpFile to 16-bit samples, from any point in it. */
class QcpPlayer {
public:
    explicit QcpPlayer(std::shared_ptr<const QcpFile> file)
        : mFile(std::move(file)), mDecoder(qcelp_decoder_create(), qcelp_decoder_destroy) {}

    bool ready() const { return mDecoder != nullptr; }
    size_t position() const { return mNext; }

    void seekToFrame(size_t frame) {
        // The decoder builds on the frames before, so give it a run-up of a fifth of a second.
        constexpr size_t kRunUp = 10;
        const size_t target = std::min(frame, mFile->frameCount());
        qcelp_decoder_reset(mDecoder.get());
        mNext = target > kRunUp ? target - kRunUp : 0;
        int16_t ignored[QCELP_SAMPLES_PER_FRAME];
        while (mNext < target) {
            decodeFrame(ignored);
        }
    }

    /** Fills samples with up to maxFrames frames and returns how many there were. */
    size_t decode(int16_t *samples, size_t maxFrames) {
        size_t done = 0;
        while (done < maxFrames && mNext < mFile->frameCount()) {
            decodeFrame(samples + done * QCELP_SAMPLES_PER_FRAME);
            done++;
        }
        return done;
    }

private:
    void decodeFrame(int16_t *samples) {
        float decoded[QCELP_SAMPLES_PER_FRAME];
        const QcpFile::Frame frame = mFile->frame(mNext++);
        qcelp_decoder_decode(mDecoder.get(), frame.rate, frame.payload, frame.payloadSize, decoded);
        for (int i = 0; i < QCELP_SAMPLES_PER_FRAME; i++) {
            samples[i] = static_cast<int16_t>(
                    lrintf(std::clamp(decoded[i] * 32768.0f, -32768.0f, 32767.0f)));
        }
    }

    std::shared_ptr<const QcpFile> mFile;
    std::unique_ptr<QcelpDecoder, void (*)(QcelpDecoder *)> mDecoder;
    size_t mNext = 0;
};

}  // namespace kosheros

#endif
