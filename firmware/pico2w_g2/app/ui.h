#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "clock_datetime.h"

// OLED screens of the G2 skeleton: clock screen and short overlays.
typedef struct {
    bool rtc_ok, rtc_osf;              // DS3231 answered; oscillator-stop flag (time not trusted)
    ds1302_datetime_t local;           // local time (Europe/Berlin), weekday 1 = Monday
    bool climate; float celsius, humidity, hpa; bool humidity_valid;
    const char *network;               // short network/NTP state text
    const char *playing;               // file name or NULL
} ui_clock_t;

void ui_clock(const ui_clock_t *view);
void ui_overlay(const char *top, const char *bottom, uint32_t ms);   // shown over the clock
// Volume overlay with a bar; percent < 0 means muted.
void ui_overlay_volume(int percent, uint32_t ms);
bool ui_overlay_active(uint64_t now_ms);
void ui_splash(const char *line1, const char *line2);
