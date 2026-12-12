#pragma once
#include <stdbool.h>
#include <stdint.h>

// Voice commands by example (0.15.0, user): the user says each command three times, the clock keeps the
// features, and a new utterance is matched against them. Speaker-dependent template matching: MFCC
// features (20 ms frames, 12 coefficients, mean removed) compared by dynamic time warping (DTW), so a
// phrase said faster or slower still matches. Pure logic, host-tested (tests/kws_test.c).
#define KWS_RATE 11025u            // the microphone stream, 44.1 kHz / 4
#define KWS_FRAME 256u             // 23 ms window
#define KWS_HOP 220u               // 20 ms step: 50 frames a second
#define KWS_COEF 12u
#define KWS_MAX_IN 160u            // frames listened to (3.2 s)
#define KWS_MAX_FRAMES 100u        // frames kept after the silence is cut (2 s)

typedef struct {                   // one utterance: 2 + 1200 bytes, stored as it is on the card
    uint16_t n;
    int8_t c[KWS_MAX_FRAMES][KWS_COEF];
} kws_feat_t;

typedef struct {                   // the extractor of one utterance (about 8 KB: keep it static)
    float win[KWS_FRAME];
    unsigned fill;
    float prev;                    // pre-emphasis
    unsigned n;
    float e[KWS_MAX_IN];           // log energy per frame
    float m[KWS_MAX_IN][KWS_COEF];
    int kept_from, kept_to;        // the frames kept by kws_end (for the log), -1 none
    float lo_db, hi_db;
} kws_t;

void kws_init(void);                                   // tables (once)
void kws_begin(kws_t *k);
void kws_push(kws_t *k, const int16_t *s, unsigned count);
// Cuts the silence, removes the mean, quantises. False: too short or too quiet to be a word.
bool kws_end(kws_t *k, kws_feat_t *out);
// DTW distance per frame (0 = the same; about 2-4 for the same word, 6+ for different words).
float kws_distance(const kws_feat_t *a, const kws_feat_t *b);
