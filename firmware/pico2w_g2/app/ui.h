#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "clock_datetime.h"
#include "timers.h"
#include "timer_controls.h"

// OLED screens of the G2 firmware: clock, timers, timer editor, finished timer, overlays.
typedef struct { g2_timer_state_t state; uint32_t remaining_s, started_s, duration_s; } ui_timer_t;
typedef struct {
    bool rtc_ok, rtc_osf;              // DS3231 answered; oscillator-stop flag (time not trusted)
    ds1302_datetime_t local;           // local time (Europe/Berlin), weekday 1 = Monday
    bool climate; float celsius, humidity, hpa; bool humidity_valid;
    const char *network;               // short network/NTP state text
    const char *playing;               // file name or NULL
    ui_timer_t timers[G2_TIMER_COUNT]; // running/paused timers appear on the clock screen
} ui_clock_t;

void ui_clock(const ui_clock_t *view);
void ui_overlay(const char *top, const char *bottom, uint32_t ms);   // shown over the clock
// Volume overlay with a bar; percent < 0 means muted.
void ui_overlay_volume(int percent, uint32_t ms);
bool ui_overlay_active(uint64_t now_ms);
void ui_splash(const char *line1, const char *line2);
void ui_timers(const ui_timer_t timers[G2_TIMER_COUNT], unsigned selected, const char *hint);
void ui_timer_editor(unsigned index, const timer_editor_t *editor);
void ui_timer_finished(unsigned index, uint32_t started_s, unsigned more_waiting, bool blink);
void ui_format_duration(char *out, unsigned size, uint32_t seconds);   // M:SS / MM:SS / H:MM:SS
