#include "encoder.h"
#include <stdio.h>
#include <math.h>

static int sink_file(void *context, const unsigned char *data, size_t size)
{
    return fwrite(data, 1, size, context) == size;
}

int main(void)
{
    const int rates[] = {32000, 44100, 48000};
    for (unsigned r = 0; r < sizeof(rates) / sizeof(rates[0]); ++r) {
      int rate = rates[r];
      for (int fmt = 0; fmt < 2; ++fmt) for (int channels = 1; channels <= 2; ++channels) {
        char path[128];
        snprintf(path, sizeof(path), "tests/test-%d-%d.%s",
                 rate, channels, fmt == IC_MP3 ? "mp3" : "ogg");
        FILE *f = fopen(path, "wb");
        if (!f) return 1;
        ic_encoder *e = ic_encoder_new((ic_format)fmt, channels, rate, 128, .4f,
                                      "test", "codec smoke test", "test");
        if (!e || !ic_encoder_headers(e, sink_file, f)) return 2;
        float l[IC_CHUNK], rr[IC_CHUNK];
        int total = rate * 2;
        for (int base = 0; base < total; base += IC_CHUNK) {
            int n = total - base < IC_CHUNK ? total - base : IC_CHUNK;
            for (int i = 0; i < n; ++i) {
                l[i] = .1f * sinf(6.283185307f * 220 * (base + i) / rate);
                rr[i] = .1f * sinf(6.283185307f * 330 * (base + i) / rate);
            }
            if (!ic_encoder_write(e, l, rr, n, sink_file, f)) return 3;
        }
        if (!ic_encoder_finish(e, sink_file, f)) return 4;
        ic_encoder_free(e);
        if (fclose(f)) return 5;
        printf("encoded %s\n", path);
      }
    }
    return 0;
}
