#include "signals.h"
#include <string.h>

static void fill(sig_rgb_t out[4], uint8_t r, uint8_t g, uint8_t b) {
    for (int i = 0; i < 4; ++i) out[i] = (sig_rgb_t){r, g, b};
}

void signals_compute(const sig_state_t *s, sig_rgb_t out[4]) {
    memset(out, 0, 4 * sizeof *out);
    uint64_t now = s->now_ms;
    if (s->alarm_ringing) {                                    // white, once per second
        uint64_t age = now >= s->ring_started_ms ? now - s->ring_started_ms : 0;
        if (age % 1000u < 300u) fill(out, 255, 255, 255);
        return;
    }
    if (s->finished_timer >= 0) {                              // orange groups of N pulses
        unsigned slot = 300u, n = (unsigned)s->finished_timer + 1u, period = n * slot + 1000u;
        unsigned p = (unsigned)((now >= s->finished_ms ? now - s->finished_ms : 0) % period);
        if (p < n * slot && p % slot < 150u) fill(out, 255, 110, 0);
        return;
    }
    if (s->birthday) {                                         // slow rainbow wave
        for (unsigned i = 0; i < 4; ++i) {
            unsigned h = (unsigned)(now / 12u + i * 64u) % 768u, k = h % 256u;
            out[i] = h < 256u ? (sig_rgb_t){(uint8_t)(255u - k), (uint8_t)k, 0} :
                     h < 512u ? (sig_rgb_t){0, (uint8_t)(255u - k), (uint8_t)k} :
                                (sig_rgb_t){(uint8_t)k, 0, (uint8_t)(255u - k)};
        }
        return;
    }
    if (s->chime_wave && now >= s->chime_ms && now - s->chime_ms < SIG_WAVE_MS) {   // soft blue-white wave
        unsigned p = (unsigned)(now - s->chime_ms);
        for (unsigned i = 0; i < 4; ++i) {                     // each LED rises and falls in 700 ms, 300 ms apart
            int t = (int)p - (int)(i * 300u);
            if (t < 0 || t >= 700) continue;
            unsigned b = t < 350 ? (unsigned)t : 700u - (unsigned)t;
            out[i] = (sig_rgb_t){(uint8_t)(b * 90u / 350u), (uint8_t)(b * 110u / 350u), (uint8_t)(b * 160u / 350u)};
        }
        return;
    }
    if (s->half_glow && now >= s->half_ms && now - s->half_ms < SIG_GLOW_MS) {        // one weak glow
        unsigned p = (unsigned)(now - s->half_ms), b = p < SIG_GLOW_MS / 2 ? p : SIG_GLOW_MS - p;
        fill(out, (uint8_t)(b * 40u / 400u), (uint8_t)(b * 50u / 400u), (uint8_t)(b * 70u / 400u));
        return;
    }
    if (s->flash != SIG_FLASH_NONE && now >= s->flash_ms && now - s->flash_ms < SIG_FLASH_MS) {
        unsigned p = (unsigned)(now - s->flash_ms);
        if (p < 120u || (p >= 240u && p < 360u)) {
            if (s->flash == SIG_FLASH_OK) fill(out, 0, 200, 0); else fill(out, 200, 0, 0);
        }
        return;
    }
    if (s->volume_shown) {                                     // fill 1-4 in white
        unsigned n = s->volume == 0 ? 0 : (s->volume + 24u) / 25u;
        for (unsigned i = 0; i < n && i < 4; ++i) out[i] = (sig_rgb_t){90, 90, 90};
        return;
    }
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) {           // last five seconds: countdown 4 -> 0
        if (s->timer_state[i] == G2_TIMER_RUNNING && s->timer_left_ms[i] > 0 && s->timer_left_ms[i] <= 4000u) {
            unsigned n = (s->timer_left_ms[i] + 999u) / 1000u;
            for (unsigned k = 0; k < n; ++k) out[k] = (sig_rgb_t){0, 120, 180};
            return;
        }
    }
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) {
        if (s->timer_state[i] == G2_TIMER_RUNNING) out[i] = (sig_rgb_t){0, 40, 60};
        else if (s->timer_state[i] == G2_TIMER_PAUSED) out[i] = (sig_rgb_t){60, 40, 0};
    }
    if (s->error) out[2] = (sig_rgb_t){160, 0, 0};
    else if (s->wifi_connecting) {                             // a dot running 0 -> 255 -> 0, 1.6 s
        unsigned p = (unsigned)(now % 1600u), b = p < 800u ? p : 1600u - p;
        out[2] = (sig_rgb_t){(uint8_t)(b * 120u / 800u), (uint8_t)(b * 120u / 800u), (uint8_t)(b * 120u / 800u)};
    }
    if (s->snoozed) {                                          // breathing yellow, 3 s
        unsigned p = (unsigned)(now % 3000u), b = p < 1500u ? p : 3000u - p;
        out[3] = (sig_rgb_t){(uint8_t)(20u + 180u * b / 1500u), (uint8_t)(14u + 126u * b / 1500u), 0};
    } else if (s->missed) out[3] = (sig_rgb_t){200, 140, 0};
}
