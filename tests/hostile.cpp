// Host test: hostile <seconds> <seed> <sample.qcp>. Damages files at random and decodes them, with
// the address and undefined-behaviour checkers on. Any problem stops the program with an error.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <random>

#include "../QcpPlayer.h"

using kosheros::QcpFile;
using kosheros::QcpPlayer;

static std::vector<uint8_t> container(const std::vector<uint8_t> &sample, std::mt19937 &rng) {
    // Keep the sample's header (everything up to the audio) and make up the audio.
    static const char kData[] = "data";
    size_t start = 0;
    while (start + 8 < sample.size() && memcmp(sample.data() + start, kData, 4)) start++;
    std::vector<uint8_t> file(sample.begin(), sample.begin() + start + 8);
    static const int kPayload[5] = {0, 3, 7, 16, 34};
    int frames = rng() % 200;
    int style = rng() % 4;
    for (int i = 0; i < frames; i++) {
        int rate = style == 0 ? 4 : rng() % 5;
        if (style == 3 && rng() % 20 == 0) rate = 14;
        file.push_back(rate);
        int payload = style == 1 ? 34 : rate == 14 ? 0 : kPayload[rate];
        uint8_t fill = rng() % 3 == 0 ? 0xff : 0;
        for (int j = 0; j < payload; j++) file.push_back(rng() % 4 ? rng() : fill);
        // The reserved bits must be clear or the frame counts as erased, so clear them mostly.
        if (rate == 4 && payload == 34 && rng() % 8) file.back() &= 0xfc;
    }
    uint32_t size = file.size() - start - 8;
    memcpy(file.data() + start + 4, &size, 4);
    return file;
}

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    std::mt19937 rng(atoi(argv[2]));
    FILE *in = fopen(argv[3], "rb");
    if (!in) return 2;
    std::vector<uint8_t> sample(1 << 20);
    sample.resize(fread(sample.data(), 1, sample.size(), in));
    fclose(in);
    long files = 0, playable = 0, frames = 0;
    for (time_t end = time(nullptr) + atoi(argv[1]); time(nullptr) < end;) {
        std::vector<uint8_t> bad = rng() % 3 ? container(sample, rng) : sample;
        for (int hits = rng() % 12; hits > 0 && !bad.empty(); hits--) {
            size_t limit = rng() % 2 ? std::min<size_t>(bad.size(), 180) : bad.size();
            bad[rng() % limit] = rng() % 3 ? rng() : 0xff;
        }
        if (rng() % 4 == 0) bad.resize(rng() % (bad.size() + 1));
        // Give the parser a heap copy of exactly the right size so that any overrun is caught.
        std::unique_ptr<uint8_t[]> exact(new uint8_t[bad.size()]);
        memcpy(exact.get(), bad.data(), bad.size());
        const size_t total = bad.size();
        const uint8_t *bytes = exact.get();
        auto file = std::make_shared<QcpFile>();
        files++;
        if (!file->parse([=](int64_t offset, void *data, size_t size) -> int64_t {
                if (offset < 0 || offset >= static_cast<int64_t>(total)) return 0;
                size_t n = std::min(size, total - static_cast<size_t>(offset));
                if (n > 1 && size > 200) n = 1 + (n * 7 / 8);  // short reads happen
                memcpy(data, bytes + offset, n);
                return n;
            })) continue;
        playable++;
        QcpPlayer player(file);
        int16_t pcm[8 * QCELP_SAMPLES_PER_FRAME];
        while (size_t n = player.decode(pcm, 8)) frames += n;
        player.seekToFrame(rng() % (file->frameCount() + 5));
        frames += player.decode(pcm, 8);
    }
    printf("%ld files, %ld playable, %ld frames, no problem found\n", files, playable, frames);
    return 0;
}
