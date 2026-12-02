#include <assert.h>
#include <string.h>
#include "signals.h"

static sig_state_t idle(uint64_t now) {
    sig_state_t s;
    memset(&s, 0, sizeof s);
    s.now_ms = now;
    s.finished_timer = -1;
    return s;
}
static int lit(const sig_rgb_t *c) { return c->r || c->g || c->b; }

int main(void) {
    sig_rgb_t o[4];
    sig_state_t s = idle(10000);
    signals_compute(&s, o);
    for (int i = 0; i < 4; ++i) assert(!lit(&o[i]));

    // timers on LED 1/2, error on LED 3 (red), missed alarm on LED 4
    s.timer_state[0] = G2_TIMER_RUNNING; s.timer_left_ms[0] = 60000;
    s.timer_state[1] = G2_TIMER_PAUSED;
    s.error = true; s.missed = true;
    signals_compute(&s, o);
    assert(o[0].b && !o[0].r && o[1].r && o[2].r == 160 && !o[2].g && o[3].r && o[3].g && !o[3].b);

    // last five seconds: countdown 4 -> 0 over the whole strip
    s.timer_left_ms[0] = 2500;
    signals_compute(&s, o);
    assert(lit(&o[0]) && lit(&o[1]) && lit(&o[2]) && !lit(&o[3]));

    // volume fill: 50 % -> two LEDs; muted -> none
    s = idle(10000); s.volume_shown = true; s.volume = 50;
    signals_compute(&s, o);
    assert(lit(&o[1]) && !lit(&o[2]));
    s.volume = 0;
    signals_compute(&s, o);
    assert(!lit(&o[0]));

    // feedback: green / red double flash, then over
    s = idle(1000); s.flash = SIG_FLASH_OK; s.flash_ms = 1000;
    signals_compute(&s, o); assert(o[0].g && !o[0].r);
    s.now_ms = 1150; signals_compute(&s, o); assert(!lit(&o[0]));      // gap
    s.now_ms = 1250; signals_compute(&s, o); assert(lit(&o[0]));       // second flash
    s.flash = SIG_FLASH_ERROR; s.now_ms = 1000; signals_compute(&s, o); assert(o[0].r && !o[0].g);
    s.now_ms = 1000 + SIG_FLASH_MS; signals_compute(&s, o); assert(!lit(&o[0]));

    // priority: a ringing alarm hides everything else; a finished timer hides the birthday
    s = idle(0); s.alarm_ringing = true; s.birthday = true; s.finished_timer = 1; s.error = true;
    signals_compute(&s, o); assert(o[0].r == 255 && o[0].g == 255 && o[2].b == 255);
    s.now_ms = 500; signals_compute(&s, o); assert(!lit(&o[2]));           // off part of the second
    s.alarm_ringing = false; s.finished_ms = 0; s.now_ms = 0;
    signals_compute(&s, o); assert(o[0].r == 255 && o[0].g == 110);        // orange, not rainbow
    // quiet mode: chime wave runs over LED 1 -> 4, half-hour glow lights all four weakly, both end
    {
        sig_state_t q = {0};
        q.finished_timer = -1;
        q.chime_wave = true; q.chime_ms = 1000;
        sig_rgb_t w[4];
        q.now_ms = 1000 + 350; signals_compute(&q, w);
        assert(w[0].b > 100 && w[3].b == 0);
        q.now_ms = 1000 + 900 + 350; signals_compute(&q, w);
        assert(w[3].b > 100 && w[0].b == 0);
        q.now_ms = 1000 + SIG_WAVE_MS + 1; signals_compute(&q, w);
        assert(w[0].b == 0 && w[3].b == 0);
        q.chime_wave = false; q.half_glow = true; q.half_ms = 5000; q.now_ms = 5400; signals_compute(&q, w);
        assert(w[0].b > 50 && w[0].b == w[3].b && w[0].b < 100);
    }
    return 0;
}
