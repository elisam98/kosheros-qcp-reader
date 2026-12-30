/*
 * Copyright (C) 2026 SafeTelecom
 * SPDX-License-Identifier: Apache-2.0
 */
#include "QcpFile.h"

#include <string.h>

#include <algorithm>

#include "qcelp_decoder.h"

namespace kosheros {
namespace {

constexpr int kErasureRate = 14;
constexpr size_t kFixedFrameSize = 35;
constexpr size_t kFormatPrefix = 2 + 16;  // version and codec id

uint32_t le32(const uint8_t *p) {
    return static_cast<uint32_t>(p[3]) << 24 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[1]) << 8 | p[0];
}

bool isQcelp13(const uint8_t *guid) {
    // The first byte is 0x41 or 0x42.
    static const uint8_t kRest[15] = {0x6d, 0x7f, 0x5e, 0x15, 0xb1, 0xd0, 0x11, 0xba,
                                      0x91, 0x00, 0x80, 0x5f, 0xb4, 0xb9, 0x7e};
    return (guid[0] == 0x41 || guid[0] == 0x42) && memcmp(guid + 1, kRest, sizeof(kRest)) == 0;
}

/** Bytes after the rate byte, or -1 when this is not a rate byte. */
int payloadSize(uint8_t rate) {
    return rate == kErasureRate ? 0 : qcelp_payload_size(rate);
}

}  // namespace

bool QcpFile::looksLikeQcp(const uint8_t header[12]) {
    return memcmp(header, "RIFF", 4) == 0 && memcmp(header + 8, "QLCM", 4) == 0;
}

bool QcpFile::parse(const ReadAt &readAt) {
    uint8_t header[12];
    if (readAt(0, header, sizeof(header)) != static_cast<int64_t>(sizeof(header)) ||
        !looksLikeQcp(header)) {
        return false;
    }

    bool knownCodec = false;
    int64_t offset = sizeof(header);
    for (int i = 0; i < kMaxChunks; i++) {
        uint8_t chunk[8];
        if (readAt(offset, chunk, sizeof(chunk)) != static_cast<int64_t>(sizeof(chunk))) {
            return false;
        }
        offset += sizeof(chunk);
        const uint32_t size = le32(chunk + 4);

        if (memcmp(chunk, "fmt ", 4) == 0) {
            uint8_t format[kFormatPrefix];
            if (size < sizeof(format) ||
                readAt(offset, format, sizeof(format)) != static_cast<int64_t>(sizeof(format)) ||
                !isQcelp13(format + 2)) {
                return false;
            }
            knownCodec = true;
        } else if (memcmp(chunk, "data", 4) == 0) {
            // splitByRate goes first: frames carry their own size through the rate byte. A file can
            // also pad every frame to the full size.
            return knownCodec && readData(readAt, offset, size) &&
                   (splitByRate() || splitByFixedSize() || !mFrameOffsets.empty());
        }
        offset += static_cast<int64_t>(size) + (size & 1);
    }
    return false;
}

bool QcpFile::readData(const ReadAt &readAt, int64_t offset, size_t size) {
    constexpr size_t kStep = 64 * 1024;
    size = std::min(size, kMaxDataBytes);
    mData.clear();
    // The size in the file may be larger than the file, so grow only as bytes really arrive.
    while (mData.size() < size) {
        const size_t have = mData.size();
        const size_t want = std::min(kStep, size - have);
        mData.resize(have + want);
        const int64_t got = readAt(offset + static_cast<int64_t>(have), mData.data() + have, want);
        if (got <= 0 || static_cast<size_t>(got) > want) {
            mData.resize(have);
            break;
        }
        mData.resize(have + static_cast<size_t>(got));
    }
    return !mData.empty();
}

/** True when the whole chunk is made of frames. Otherwise keeps the frames before the bad spot. */
bool QcpFile::splitByRate() {
    mFrameOffsets.clear();
    size_t position = 0;
    while (position < mData.size() && mFrameOffsets.size() < kMaxFrames) {
        const int payload = payloadSize(mData[position]);
        if (payload < 0) {
            return false;
        }
        const size_t next = position + 1 + static_cast<size_t>(payload);
        if (next > mData.size()) {
            break;  // the last frame was cut off
        }
        mFrameOffsets.push_back(static_cast<uint32_t>(position));
        position = next;
    }
    return !mFrameOffsets.empty();
}

bool QcpFile::splitByFixedSize() {
    const size_t count = std::min(mData.size() / kFixedFrameSize, kMaxFrames);
    for (size_t i = 0; i < count; i++) {
        if (payloadSize(mData[i * kFixedFrameSize]) < 0) {
            return false;  // leaves what splitByRate found
        }
    }
    if (count == 0) {
        return false;
    }
    mFrameOffsets.clear();
    for (size_t i = 0; i < count; i++) {
        mFrameOffsets.push_back(static_cast<uint32_t>(i * kFixedFrameSize));
    }
    return true;
}

QcpFile::Frame QcpFile::frame(size_t index) const {
    if (index >= mFrameOffsets.size()) {
        return {-1, nullptr, 0};
    }
    const uint8_t *start = mData.data() + mFrameOffsets[index];
    const int rate = start[0] == kErasureRate ? -1 : start[0];
    const int payload = payloadSize(start[0]);
    return {rate, start + 1, payload > 0 ? static_cast<size_t>(payload) : 0};
}

}  // namespace kosheros
