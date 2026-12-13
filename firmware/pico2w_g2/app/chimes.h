#pragma once
#include <stdbool.h>
#include <stdint.h>

// Hourly chime, half-hour signal and quiet hours (G2 0.6.0, scheme approved 2026-12-01).
// Pure logic, host-tested (tests/chimes_test.c); main.c plays the result.
typedef enum { CHIME_OFF, CHIME_STRIKES, CHIME_BEEP, CHIME_VOICE } chime_mode_t;   // beep: built-in double beep;
                                                // voice (0.14.0): the hour spoken, "Семнадцать часов ровно" (main.c)
typedef struct {
    uint8_t mode;              // chime_mode_t
    bool melody;               // strike00.wav before the strikes
    bool half;                 // signal at half past
    bool quiet_on;
    uint16_t quiet_start, quiet_end;   // minutes of the day; quiet from start (incl.) to end (excl.)
    // 0.15.7 (user: on workdays the quiet hours end at 6, on days off at 8): a second window for the
    // nights before a day off. A night belongs to the morning it ends in: the evening before a day off
    // starts at the day-off start, a day-off morning ends at the day-off end.
    uint16_t off_start, off_end;
    uint8_t off_days;          // bit 0 = Monday ... bit 6 = Sunday; 0: the one window every day
    uint8_t weekday;           // today, 1 = Monday ... 7 = Sunday; 0 unknown (the workday window)
} chime_cfg_t;

typedef enum { CHIME_NONE, CHIME_HOUR, CHIME_HALF } chime_kind_t;

// Quiet hours, also across midnight (22:00-07:00); start == end means never quiet.
bool chime_quiet(const chime_cfg_t *c, unsigned minute_of_day);
// What is due at hh:mm (once per slot: *last holds the last slot fired, -1 at start).
chime_kind_t chime_due(const chime_cfg_t *c, uint8_t hour, uint8_t minute, int *last);
unsigned chime_strikes(uint8_t hour);   // 0 and 12 -> 12, 13 -> 1

// A chime as a list of steps; each step plays a card file or, if it is missing, a built-in sound.
typedef enum {
    STEP_MELODY,       // chimes/strike00.wav; nothing if missing
    STEP_STRIKES,      // chimes/strikeNN.wav (N strikes); if missing: N x STEP_STRIKE1
    STEP_STRIKE1,      // chimes/strike01.wav once; if missing: the built-in bell for all remaining strikes
    STEP_BEEP2,        // built-in double beep
    STEP_HALF,         // chimes/half.wav; if missing: built-in single beep
} chime_step_kind_t;
typedef struct { chime_step_kind_t kind; uint8_t count; } chime_step_t;
#define CHIME_MAX_STEPS 14
unsigned chime_plan(const chime_cfg_t *c, chime_kind_t kind, uint8_t hour, chime_step_t out[CHIME_MAX_STEPS]);
// STEP_STRIKES whose file is missing becomes `count` single strikes.
unsigned chime_expand_strikes(const chime_step_t *step, chime_step_t out[CHIME_MAX_STEPS]);
