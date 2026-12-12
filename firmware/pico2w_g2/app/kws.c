#include "kws.h"
#include <math.h>
#include <string.h>

#define NMEL 20u
#define NBIN (KWS_FRAME / 2u + 1u)
#define PI_F 3.14159265f
#define QSCALE 6.0f                // int8 per cepstral unit (mean removed: values about -20..20)

static float hamming[KWS_FRAME], tw_re[KWS_FRAME / 2], tw_im[KWS_FRAME / 2];
static uint8_t mel_lo[NMEL], mel_mid[NMEL], mel_hi[NMEL];
static float dct[KWS_COEF][NMEL];
static unsigned short bitrev[KWS_FRAME];
static bool ready;

static float hz_to_mel(float f) { return 2595.0f * log10f(1.0f + f / 700.0f); }
static float mel_to_hz(float m) { return 700.0f * (powf(10.0f, m / 2595.0f) - 1.0f); }

void kws_init(void) {
    if (ready) return;
    for (unsigned i = 0; i < KWS_FRAME; ++i) hamming[i] = 0.54f - 0.46f * cosf(2.0f * PI_F * (float)i / (KWS_FRAME - 1));
    for (unsigned i = 0; i < KWS_FRAME / 2; ++i) { tw_re[i] = cosf(-2.0f * PI_F * i / KWS_FRAME); tw_im[i] = sinf(-2.0f * PI_F * i / KWS_FRAME); }
    unsigned bits = 0; while ((1u << bits) < KWS_FRAME) ++bits;
    for (unsigned i = 0; i < KWS_FRAME; ++i) { unsigned r = 0; for (unsigned b = 0; b < bits; ++b) if (i & (1u << b)) r |= 1u << (bits - 1 - b); bitrev[i] = (unsigned short)r; }
    // 20 triangular mel filters from 100 Hz to 5 kHz
    float lo = hz_to_mel(100.0f), hi = hz_to_mel(5000.0f);
    unsigned pts[NMEL + 2];
    for (unsigned i = 0; i < NMEL + 2; ++i) {
        float hz = mel_to_hz(lo + (hi - lo) * (float)i / (NMEL + 1));
        pts[i] = (unsigned)(hz * KWS_FRAME / KWS_RATE + 0.5f);
    }
    for (unsigned j = 0; j < NMEL; ++j) {
        mel_lo[j] = (uint8_t)pts[j]; mel_mid[j] = (uint8_t)(pts[j + 1] > pts[j] ? pts[j + 1] : pts[j] + 1);
        mel_hi[j] = (uint8_t)(pts[j + 2] > mel_mid[j] ? pts[j + 2] : mel_mid[j] + 1u);
    }
    for (unsigned k = 0; k < KWS_COEF; ++k)
        for (unsigned j = 0; j < NMEL; ++j) dct[k][j] = cosf(PI_F * (float)(k + 1) * ((float)j + 0.5f) / NMEL);
    ready = true;
}

static void fft(float *re, float *im) {
    for (unsigned i = 0; i < KWS_FRAME; ++i) {
        unsigned j = bitrev[i];
        if (j > i) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (unsigned len = 2; len <= KWS_FRAME; len <<= 1) {
        unsigned half = len / 2, step = KWS_FRAME / len;
        for (unsigned i = 0; i < KWS_FRAME; i += len)
            for (unsigned j = 0; j < half; ++j) {
                float wr = tw_re[j * step], wi = tw_im[j * step];
                unsigned a = i + j, b = a + half;
                float xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
            }
    }
}

static void frame(kws_t *k) {
    if (k->n >= KWS_MAX_IN) return;
    static float re[KWS_FRAME], im[KWS_FRAME];
    for (unsigned i = 0; i < KWS_FRAME; ++i) { re[i] = k->win[i] * hamming[i]; im[i] = 0; }
    fft(re, im);
    float p[NBIN], energy = 1e-6f;
    for (unsigned b = 0; b < NBIN; ++b) { p[b] = re[b] * re[b] + im[b] * im[b]; energy += p[b]; }
    float mel[NMEL];
    for (unsigned j = 0; j < NMEL; ++j) {
        float s = 1e-6f;
        for (unsigned b = mel_lo[j]; b < mel_hi[j] && b < NBIN; ++b)
            s += p[b] * (b < mel_mid[j] ? (float)(b - mel_lo[j]) / (float)(mel_mid[j] - mel_lo[j])
                                        : (float)(mel_hi[j] - b) / (float)(mel_hi[j] - mel_mid[j]));
        mel[j] = logf(s);
    }
    for (unsigned c = 0; c < KWS_COEF; ++c) { float s = 0; for (unsigned j = 0; j < NMEL; ++j) s += dct[c][j] * mel[j]; k->m[k->n][c] = s; }
    k->e[k->n] = 10.0f * log10f(energy);
    ++k->n;
}

void kws_begin(kws_t *k) { kws_init(); k->fill = 0; k->prev = 0; k->n = 0; }

void kws_push(kws_t *k, const int16_t *s, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        float x = (float)s[i];
        k->win[k->fill++] = x - 0.97f * k->prev;               // pre-emphasis
        k->prev = x;
        if (k->fill == KWS_FRAME) {
            frame(k);
            memmove(k->win, k->win + KWS_HOP, (KWS_FRAME - KWS_HOP) * sizeof k->win[0]);
            k->fill = KWS_FRAME - KWS_HOP;
        }
    }
}

bool kws_end(kws_t *k, kws_feat_t *out) {
    out->n = 0;
    if (k->n < 10u) return false;
    // speech = frames well above the quietest ones and not far below the loudest
    float lo = 1e9f, hi = -1e9f;
    for (unsigned i = 0; i < k->n; ++i) { if (k->e[i] < lo) lo = k->e[i]; if (k->e[i] > hi) hi = k->e[i]; }
    if (hi - lo < 12.0f) return false;                          // no word: only noise
    float thr = lo + 0.35f * (hi - lo);
    if (thr < hi - 40.0f) thr = hi - 40.0f;
    k->lo_db = lo; k->hi_db = hi; k->kept_from = k->kept_to = -1;
    // 0.15.5: the loudest stretch of speech, not everything from the first to the last loud frame. Taken
    // from the page, the 2.5 s window often kept all 100 frames: short loud bits (clicks, the radio,
    // a breath) before or after the word were counted as speech. Stretches less than 0.2 s apart are one
    // phrase ("следующий | трек"); a stretch of one or two frames alone is not speech.
    int a = -1, b = -1; float best = 0;
    for (unsigned i = 0; i < k->n;) {
        if (k->e[i] < thr) { ++i; continue; }
        unsigned s = i, e = i, gap = 0; float sum = 0;
        for (unsigned j = i; j < k->n && gap <= 10u; ++j) {
            if (k->e[j] >= thr) { e = j; gap = 0; sum += k->e[j] - thr; } else ++gap;
        }
        if (e - s + 1u >= 3u && sum > best) { best = sum; a = (int)s; b = (int)e; }
        i = e + 1u;
    }
    if (a < 0) return false;
    // 0.15.6: the soft edges (the "с" of "Стоп", the "ч" of "час") are quieter than the threshold: extend
    // while the frames stay above a lower one, at most 0.2 s on each side, then one frame more.
    float soft = lo + 0.15f * (hi - lo);
    for (int g = 0; g < 10 && a > 0 && k->e[a - 1] >= soft; ++g) --a;
    for (int g = 0; g < 10 && b + 1 < (int)k->n && k->e[b + 1] >= soft; ++g) ++b;
    a = a > 1 ? a - 1 : 0; b = b + 1 < (int)k->n ? b + 1 : (int)k->n - 1;
    k->kept_from = a; k->kept_to = b;
    unsigned n = (unsigned)(b - a + 1);
    if (n < 8u) return false;                                   // under 0.16 s: not a command ("стоп" can be short)
    if (n > KWS_MAX_FRAMES) n = KWS_MAX_FRAMES;
    float mean[KWS_COEF] = {0};
    for (unsigned i = 0; i < n; ++i) for (unsigned c = 0; c < KWS_COEF; ++c) mean[c] += k->m[a + i][c];
    for (unsigned c = 0; c < KWS_COEF; ++c) mean[c] /= (float)n;
    for (unsigned i = 0; i < n; ++i)
        for (unsigned c = 0; c < KWS_COEF; ++c) {
            float v = (k->m[a + i][c] - mean[c]) * QSCALE;
            out->c[i][c] = (int8_t)(v > 127.0f ? 127 : v < -127.0f ? -127 : (int)lrintf(v));
        }
    out->n = (uint16_t)n;
    return true;
}

static float frame_dist(const int8_t *x, const int8_t *y) {
    int32_t s = 0;
    for (unsigned c = 0; c < KWS_COEF; ++c) { int32_t d = (int32_t)x[c] - y[c]; s += d * d; }
    return sqrtf((float)s) / QSCALE;
}

float kws_distance(const kws_feat_t *a, const kws_feat_t *b) {
    unsigned n = a->n, m = b->n;
    if (!n || !m) return 1e9f;
    if (n > 2u * m + 10u || m > 2u * n + 10u) return 1e9f;     // far too different in length
    static float row0[KWS_MAX_FRAMES + 1], row1[KWS_MAX_FRAMES + 1];
    float *prev = row0, *cur = row1;
    const float inf = 1e30f;
    for (unsigned j = 0; j <= m; ++j) prev[j] = inf;
    prev[0] = 0;
    // symmetric steps (diagonal counts twice), normalised by n + m
    static float cost_prev[KWS_MAX_FRAMES + 1];
    for (unsigned i = 1; i <= n; ++i) {
        cur[0] = inf;
        for (unsigned j = 1; j <= m; ++j) {
            float d = frame_dist(a->c[i - 1], b->c[j - 1]);
            float best = prev[j - 1] + 2.0f * d;
            if (prev[j] + d < best) best = prev[j] + d;
            if (cur[j - 1] + d < best) best = cur[j - 1] + d;
            cur[j] = best;
        }
        float *t = prev; prev = cur; cur = t;
    }
    (void)cost_prev;
    return prev[m] / (float)(n + m);
}
