// Host tool: qcp2wav in.qcp out.wav [startMs]. Used to compare with FFmpeg's own decoder.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../QcpPlayer.h"

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    FILE *in = fopen(argv[1], "rb");
    if (!in) return 2;
    auto file = std::make_shared<kosheros::QcpFile>();
    bool ok = file->parse([in](int64_t offset, void *data, size_t size) -> int64_t {
        return fseek(in, offset, SEEK_SET) ? -1 : static_cast<int64_t>(fread(data, 1, size, in));
    });
    fclose(in);
    if (!ok) { puts("not playable"); return 1; }
    kosheros::QcpPlayer player(file);
    player.seekToFrame(argc > 3 ? atoi(argv[3]) / 20 : 0);
    std::vector<int16_t> pcm(file->frameCount() * QCELP_SAMPLES_PER_FRAME);
    size_t frames = player.decode(pcm.data(), file->frameCount());
    uint32_t bytes = frames * QCELP_SAMPLES_PER_FRAME * 2, riff = bytes + 36, fmt = 16, rate = 8000, bps = 16000;
    uint16_t pcmTag = 1, ch = 1, align = 2, bits = 16;
    FILE *out = fopen(argv[2], "wb");
    if (!out) return 2;
    fwrite("RIFF", 1, 4, out); fwrite(&riff, 4, 1, out); fwrite("WAVEfmt ", 1, 8, out); fwrite(&fmt, 4, 1, out);
    fwrite(&pcmTag, 2, 1, out); fwrite(&ch, 2, 1, out); fwrite(&rate, 4, 1, out); fwrite(&bps, 4, 1, out);
    fwrite(&align, 2, 1, out); fwrite(&bits, 2, 1, out); fwrite("data", 1, 4, out); fwrite(&bytes, 4, 1, out);
    fwrite(pcm.data(), 1, bytes, out);
    fclose(out);
    printf("%zu frames, %.2f s\n", frames, file->durationUs() / 1e6);
    return 0;
}
