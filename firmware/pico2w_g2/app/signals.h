#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "timers.h"

// Four WS2812 signals (UI_CONCEPT signal dictionary; G2 0.4). Pure logic, host-tested: the state
// goes in, four colours come out. LED 1-2 belong to timers 1-2, LED 3 to the system, LED 4 to
// alarms; whole-strip signals override them in this order: alarm ringing, finished timer,
// birthday, command feedback, volume, last five seconds of a timer.
// Rules: at most two flashes per second; errors and "not possible" in red, never flashing fast.
typedef enum { SIG_FLASH_NONE, SIG_FLASH_OK, SIG_FLASH_ERROR } sig_flash_t;

typedef struct {
    uint64_t now_ms;
    bool alarm_ringing; uint64_t ring_started_ms;
    int finished_timer; uint64_t finished_ms;          // -1: none; 0/1: timer 1/2 finished
    bool birthday;
    sig_flash_t flash; uint64_t flash_ms;               // one-shot double flash
    bool volume_shown; unsigned volume;                 // fill 1-4 while the volume changes
    g2_timer_state_t timer_state[G2_TIMER_COUNT];
    uint32_t timer_left_ms[G2_TIMER_COUNT];
    bool snoozed, missed;                               // LED 4
    bool error;                                         // LED 3 steady red: no card, clock time not set
    bool wifi_connecting;                               // LED 3 white back-and-forth
    // Quiet mode (0.8.0): the chime or half-hour signal shown as light instead of sound.
    bool chime_wave; uint64_t chime_ms;                 // full hour: a soft wave over LED 1 -> 4
    bool half_glow; uint64_t half_ms;                   // half past: one weak glow of all four
} sig_state_t;
#define SIG_WAVE_MS 1600u
#define SIG_GLOW_MS 800u

typedef struct { uint8_t r, g, b; } sig_rgb_t;

#define SIG_FLASH_MS 600u                               // double flash: 120 on, 120 off, 120 on, rest dark

void signals_compute(const sig_state_t *s, sig_rgb_t out[4]);
