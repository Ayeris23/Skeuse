#ifndef HDR_BRACKET_H
#define HDR_BRACKET_H
#include <stddef.h>
#include <stdint.h>

static unsigned hdr_parse_target(const char *s, size_t n) {
    if (n == 3 && s[0] == '6' && s[1] == '4' && s[2] == '\n') return 64;
    if (n == 4 && s[3] == '\n') {
        if (s[0]=='1' && s[1]=='1' && s[2]=='2') return 112;
        if (s[0]=='1' && s[1]=='5' && s[2]=='8') return 158;
    }
    return 0;
}

typedef struct {
    unsigned count, sum, dark, bright, clipped;
} HDRLumaStats;

static HDRLumaStats hdr_sample_luma(const uint8_t *y, size_t stride) {
    HDRLumaStats s = {0,0,0,0,0};
    if (!y || stride < 4032) return s;
    for (unsigned r = 12; r < 3024; r += 25) {
        for (unsigned x = 12; x < 4032; x += 25) {
            unsigned v = y[r*stride+x];
            s.count++;
            s.sum += v;
            s.dark += v <= 16;
            s.bright += v >= 226;
            s.clipped += v >= 251;
        }
    }
    return s;
}
#endif
