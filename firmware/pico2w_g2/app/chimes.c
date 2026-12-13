#include "chimes.h"

// The window of the night that ends on the morning of day d (1..7; 0 = unknown: the workday one).
static void window(const chime_cfg_t *c, unsigned d, unsigned *s, unsigned *e) {
    bool off = d >= 1 && d <= 7 && (c->off_days >> (d - 1u)) & 1u;
    *s = off ? c->off_start : c->quiet_start; *e = off ? c->off_end : c->quiet_end;
}

bool chime_quiet(const chime_cfg_t *c, unsigned t) {
    if (!c->quiet_on) return false;
    unsigned s, e, d = c->weekday;
    window(c, d, &s, &e);                                     // the night ending this morning
    if (s < e && t >= s && t < e) return true;                // a window within the day
    if (s > e && t < e) return true;                          // the morning part
    unsigned s2, e2;
    window(c, d ? d % 7u + 1u : 0u, &s2, &e2);                // the night ending tomorrow morning
    return s2 > e2 && t >= s2;                                // its evening part
}

unsigned chime_strikes(uint8_t hour) { unsigned h = hour % 12u; return h ? h : 12u; }

chime_kind_t chime_due(const chime_cfg_t *c, uint8_t hour, uint8_t minute, int *last) {
    if (minute != 0 && minute != 30) return CHIME_NONE;
    int slot = hour * 2 + (minute == 30);
    if (*last == slot) return CHIME_NONE;
    *last = slot;
    if (chime_quiet(c, hour * 60u + minute)) return CHIME_NONE;
    if (minute == 0) return c->mode == CHIME_OFF ? CHIME_NONE : CHIME_HOUR;
    return c->half ? CHIME_HALF : CHIME_NONE;
}

unsigned chime_plan(const chime_cfg_t *c, chime_kind_t kind, uint8_t hour, chime_step_t out[CHIME_MAX_STEPS]) {
    unsigned n = 0;
    if (kind == CHIME_HALF) { out[n++] = (chime_step_t){STEP_HALF, 1}; return n; }
    if (kind != CHIME_HOUR) return 0;
    if (c->mode == CHIME_BEEP) { out[n++] = (chime_step_t){STEP_BEEP2, 1}; return n; }
    if (c->mode != CHIME_STRIKES) return 0;
    if (c->melody) out[n++] = (chime_step_t){STEP_MELODY, 1};
    out[n++] = (chime_step_t){STEP_STRIKES, (uint8_t)chime_strikes(hour)};
    return n;
}

unsigned chime_expand_strikes(const chime_step_t *step, chime_step_t out[CHIME_MAX_STEPS]) {
    unsigned n = 0;
    for (unsigned i = 0; i < step->count && n < CHIME_MAX_STEPS; ++i) out[n++] = (chime_step_t){STEP_STRIKE1, 1};
    return n;
}
