// Hourly chime, half-hour signal and quiet hours (app/chimes.c).
#include <assert.h>
#include "chimes.h"

int main(void) {
    chime_cfg_t c = {CHIME_STRIKES, false, true, true, 22 * 60, 7 * 60};
    assert(chime_quiet(&c, 22 * 60) && chime_quiet(&c, 23 * 60 + 30) && chime_quiet(&c, 0) && chime_quiet(&c, 6 * 60 + 59));
    assert(!chime_quiet(&c, 7 * 60) && !chime_quiet(&c, 21 * 60 + 30) && !chime_quiet(&c, 12 * 60));
    chime_cfg_t day = c; day.quiet_start = 13 * 60; day.quiet_end = 15 * 60;     // not across midnight
    assert(chime_quiet(&day, 14 * 60) && !chime_quiet(&day, 15 * 60) && !chime_quiet(&day, 12 * 60 + 59));
    day.quiet_end = day.quiet_start;
    assert(!chime_quiet(&day, 13 * 60));                                          // start == end: never
    day.quiet_on = false; day.quiet_end = 15 * 60;
    assert(!chime_quiet(&day, 14 * 60));

    assert(chime_strikes(0) == 12 && chime_strikes(12) == 12 && chime_strikes(13) == 1 && chime_strikes(23) == 11);

    int last = -1;
    assert(chime_due(&c, 7, 0, &last) == CHIME_HOUR);       // the end of the quiet hours chimes
    assert(chime_due(&c, 7, 0, &last) == CHIME_NONE);       // once per slot
    assert(chime_due(&c, 7, 1, &last) == CHIME_NONE);
    assert(chime_due(&c, 7, 30, &last) == CHIME_HALF);
    assert(chime_due(&c, 22, 0, &last) == CHIME_NONE);      // quiet from 22:00
    assert(chime_due(&c, 6, 30, &last) == CHIME_NONE);
    c.half = false;
    assert(chime_due(&c, 8, 30, &last) == CHIME_NONE);
    c.mode = CHIME_OFF;
    assert(chime_due(&c, 9, 0, &last) == CHIME_NONE);

    chime_step_t s[CHIME_MAX_STEPS];
    c.mode = CHIME_STRIKES; c.melody = true;
    unsigned n = chime_plan(&c, CHIME_HOUR, 15, s);
    assert(n == 2 && s[0].kind == STEP_MELODY && s[1].kind == STEP_STRIKES && s[1].count == 3);
    c.melody = false;
    n = chime_plan(&c, CHIME_HOUR, 0, s);
    assert(n == 1 && s[0].count == 12);
    chime_step_t e[CHIME_MAX_STEPS];
    assert(chime_expand_strikes(&s[0], e) == 12 && e[11].kind == STEP_STRIKE1);
    c.mode = CHIME_BEEP;
    n = chime_plan(&c, CHIME_HOUR, 9, s);
    assert(n == 1 && s[0].kind == STEP_BEEP2);
    n = chime_plan(&c, CHIME_HALF, 9, s);
    assert(n == 1 && s[0].kind == STEP_HALF);
    return 0;
}
