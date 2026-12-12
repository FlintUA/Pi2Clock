// Host test of the voice command matcher (0.15.0): unit checks on synthetic sound; with a folder argument
// it also enrols cmdK_0..2.wav of each command and recognises the other takes (11025 Hz mono 16-bit WAV).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kws.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); ++failures; } } while (0)

static kws_t k;
// A "word": silence, then tones gliding from f0 to f1 over len seconds at the given speed, then silence.
static bool word(kws_feat_t *out, float f0, float f1, float len, float noise) {
    static int16_t s[KWS_RATE * 3];
    unsigned n = 0, pad = KWS_RATE / 3, body = (unsigned)(len * KWS_RATE);
    float ph = 0, ph2 = 0;
    srand(1);
    for (unsigned i = 0; i < pad + body + pad && n < sizeof s / sizeof s[0]; ++i) {
        float x = noise * ((float)rand() / RAND_MAX - 0.5f);
        if (i >= pad && i < pad + body) {
            float t = (float)(i - pad) / body, f = f0 + (f1 - f0) * t;
            ph += 2.0f * 3.14159265f * f / KWS_RATE; ph2 += 2.0f * 3.14159265f * 2.7f * f / KWS_RATE;
            x += 6000.0f * sinf(3.14159265f * t) * (sinf(ph) + 0.5f * sinf(ph2));
        }
        s[n++] = (int16_t)x;
    }
    kws_begin(&k); kws_push(&k, s, n);
    return kws_end(&k, out);
}

static int16_t *read_wav(const char *path, unsigned *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    static unsigned char hdr[44];
    if (fread(hdr, 1, 44, f) != 44) { fclose(f); return NULL; }
    fseek(f, 0, SEEK_END); long size = ftell(f) - 44; fseek(f, 44, SEEK_SET);
    int16_t *s = malloc((size_t)size);
    *n = (unsigned)(fread(s, 2, (size_t)size / 2, f));
    fclose(f);
    return s;
}

static bool feat_of(const char *path, kws_feat_t *out) {
    unsigned n; int16_t *s = read_wav(path, &n);
    if (!s) return false;
    kws_begin(&k); kws_push(&k, s, n); free(s);
    return kws_end(&k, out);
}

#define MAXC 8
#define MAXT 12
static kws_feat_t enrol[MAXC][3], test[MAXC][MAXT];

static int eval(const char *dir) {
    unsigned ncmd = 0, ntest[MAXC] = {0};
    char p[512];
    for (unsigned c = 0; c < MAXC; ++c) {
        snprintf(p, sizeof p, "%s/cmd%u_0.wav", dir, c);
        if (!feat_of(p, &enrol[c][0])) break;
        for (unsigned t = 1; t < 3; ++t) { snprintf(p, sizeof p, "%s/cmd%u_%u.wav", dir, c, t); feat_of(p, &enrol[c][t]); }
        for (unsigned t = 3; t < 3 + MAXT; ++t) { snprintf(p, sizeof p, "%s/cmd%u_%u.wav", dir, c, t); if (!feat_of(p, &test[c][ntest[c]])) { FILE *f = fopen(p, "rb"); if (f) { fclose(f); printf("cmd%u take %u: no word (%u frames, %.0f..%.0f dB)\n", c, t, k.n, (double)k.lo_db, (double)k.hi_db); continue; } break; } ++ntest[c]; }
        ++ncmd;
    }
    for (unsigned c = 0; c < ncmd; ++c)
        printf("cmd%u enrolment: %.2f %.2f %.2f\n", c, (double)kws_distance(&enrol[c][0], &enrol[c][1]),
               (double)kws_distance(&enrol[c][0], &enrol[c][2]), (double)kws_distance(&enrol[c][1], &enrol[c][2]));
    unsigned ok = 0, all = 0, rejected = 0;
    for (unsigned c = 0; c < ncmd; ++c)
        for (unsigned t = 0; t < ntest[c]; ++t) {
            float best = 1e9f, second = 1e9f; unsigned bc = 0;
            for (unsigned e = 0; e < ncmd; ++e) {
                float d = 1e9f;
                for (unsigned r = 0; r < 3; ++r) { float x = kws_distance(&test[c][t], &enrol[e][r]); if (x < d) d = x; }
                if (d < best) { second = best; best = d; bc = e; } else if (d < second) second = d;
            }
            ++all; if (bc == c) ++ok;
            printf("cmd%u take %u -> cmd%u  best %.2f second %.2f ratio %.2f%s\n", c, t + 3, bc, (double)best, (double)second,
                   (double)(best / second), bc == c ? "" : "  WRONG");
        }
    // out of vocabulary: files oov_N.wav
    for (unsigned t = 0; t < 20; ++t) {
        snprintf(p, sizeof p, "%s/oov_%u.wav", dir, t);
        kws_feat_t f; if (!feat_of(p, &f)) break;
        float best = 1e9f; unsigned bc = 0;
        for (unsigned e = 0; e < ncmd; ++e) for (unsigned r = 0; r < 3; ++r) { float x = kws_distance(&f, &enrol[e][r]); if (x < best) { best = x; bc = e; } }
        printf("oov %u -> nearest cmd%u at %.2f\n", t, bc, (double)best);
        ++rejected;
    }
    printf("%u commands, %u of %u takes right (%.0f %%)\n", ncmd, ok, all, all ? 100.0 * ok / all : 0.0);
    return 0;
}

int main(int argc, char **argv) {
    kws_init();
    kws_feat_t a, b, c, d;
    CHECK(word(&a, 300, 900, 0.6f, 200), "rising word extracted");
    CHECK(a.n >= 25 && a.n <= 45, "rising word length %u frames", a.n);
    CHECK(word(&b, 300, 900, 0.9f, 200), "slower word extracted");
    CHECK(word(&c, 900, 300, 0.6f, 200), "falling word extracted");
    float same = kws_distance(&a, &a), slow = kws_distance(&a, &b), other = kws_distance(&a, &c);
    printf("distances: same %.2f, slower %.2f, other word %.2f\n", (double)same, (double)slow, (double)other);
    CHECK(same < 0.01f, "a word matches itself");
    CHECK(slow < other, "the same word said slower is nearer than another word");
    CHECK(!word(&d, 300, 900, 0.0f, 200), "only noise is not a word");
    // 0.15.5: clicks before and after the word in a 2.5 s window are not part of it
    {
        static int16_t w[KWS_RATE * 5 / 2];
        unsigned n = sizeof w / sizeof w[0];
        srand(2);
        float ph = 0;
        for (unsigned i = 0; i < n; ++i) {
            float x = 200.0f * ((float)rand() / RAND_MAX - 0.5f);
            unsigned s0 = KWS_RATE * 8u / 10u, len = KWS_RATE * 6u / 10u;
            if (i >= s0 && i < s0 + len) { float t = (float)(i - s0) / len; ph += 2.0f * 3.14159265f * (300.0f + 600.0f * t) / KWS_RATE; x += 6000.0f * sinf(3.14159265f * t) * sinf(ph); }
            if (i % (KWS_RATE / 3u) < 40u && (i < s0 - 2000u || i > s0 + len + 2000u)) x += (i & 1u) ? 9000.0f : -9000.0f;   // a click every 0.33 s
            w[i] = (int16_t)x;
        }
        kws_feat_t f;
        kws_begin(&k); kws_push(&k, w, n);
        CHECK(kws_end(&k, &f), "word between clicks extracted");
        printf("word between clicks: %u frames (kept %d..%d), word alone %u\n", f.n, k.kept_from, k.kept_to, a.n);
        CHECK(f.n >= 25 && f.n <= 40, "clicks not kept: %u frames", f.n);
    }
    if (argc > 1) eval(argv[1]);
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    puts("kws: all cases passed");
    return 0;
}
