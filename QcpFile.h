/*
 * Copyright (C) 2026 SafeTelecom
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef KOSHEROS_QCP_FILE_H
#define KOSHEROS_QCP_FILE_H

#include <stddef.h>
#include <stdint.h>

#include <functional>
#include <vector>

namespace kosheros {

/**
 * A .qcp file (RFC 3625) with QCELP-13 speech, the format Verizon turns picture message audio into.
 *
 * The file is untrusted: it comes from whoever sent the message. Everything is copied in and
 * measured once, so that later reads only touch frames that are known to be complete.
 */
class QcpFile {
public:
    /** Reads up to size bytes at offset and returns how many it got, or a negative error. */
    using ReadAt = std::function<int64_t(int64_t offset, void *data, size_t size)>;

    static constexpr int64_t kFrameDurationUs = 20000;

    struct Frame {
        int rate;  // -1 for an erased frame
        const uint8_t *payload;
        size_t payloadSize;
    };

    static bool looksLikeQcp(const uint8_t header[12]);

    /** False when this is not a QCELP-13 file or has no complete frame. */
    bool parse(const ReadAt &readAt);

    size_t frameCount() const { return mFrameOffsets.size(); }
    int64_t durationUs() const { return static_cast<int64_t>(frameCount()) * kFrameDurationUs; }
    Frame frame(size_t index) const;

private:
    // About 40 minutes at full rate. A picture message holds a few minutes at most.
    static constexpr size_t kMaxDataBytes = 4 * 1024 * 1024;
    // Two hours. Keeps a file of empty frames from using a lot of memory.
    static constexpr size_t kMaxFrames = 2 * 60 * 60 * 50;
    static constexpr int kMaxChunks = 64;

    bool readData(const ReadAt &readAt, int64_t offset, size_t size);
    bool splitByRate();
    bool splitByFixedSize();

    std::vector<uint8_t> mData;
    std::vector<uint32_t> mFrameOffsets;
};

}  // namespace kosheros

#endif
