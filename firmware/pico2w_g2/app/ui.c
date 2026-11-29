#include "ui.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "ssd1322.h"

static char overlay_top[40], overlay_bottom[40];
static uint64_t overlay_until_ms;
static int overlay_volume = -2;   // -2: text overlay, -1: muted, 0..100: bar

static const char *weekday_name(uint8_t d) {
    static const char *const n[] = {"", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    return d >= 1 && d <= 7 ? n[d] : "";
}

static int text_width_small(const char *s) { return 7 * (int)strlen(s); }
static int text_width_big(const char *s) {
    int w = 0;
    for (; *s; ++s) w += *s == ':' ? 15 : 25;
    return w;
}

void ui_overlay(const char *top, const char *bottom, uint32_t ms) {
    snprintf(overlay_top, sizeof overlay_top, "%s", top ? top : "");
    snprintf(overlay_bottom, sizeof overlay_bottom, "%s", bottom ? bottom : "");
    overlay_until_ms = to_ms_since_boot(get_absolute_time()) + ms;
    overlay_volume = -2;
}

void ui_overlay_volume(int percent, uint32_t ms) {
    ui_overlay("Volume", "", ms);
    overlay_volume = percent < 0 ? -1 : percent > 100 ? 100 : percent;
}

bool ui_overlay_active(uint64_t now_ms) { return overlay_until_ms && now_ms < overlay_until_ms; }

void ui_splash(const char *line1, const char *line2) {
    fb_clear(0);
    fb_text_small((OLED_W - text_width_small(line1)) / 2, 18, line1, 15);
    fb_text_small((OLED_W - text_width_small(line2)) / 2, 34, line2, 7);
    ssd1322_flush();
}

void ui_clock(const ui_clock_t *v) {
    char line[48];
    uint64_t now = to_ms_since_boot(get_absolute_time());
    fb_clear(0);
    if (ui_overlay_active(now) && overlay_volume >= -1) {
        // Volume: label, a bar with 10 % ticks, the number (or "Muted") below.
        fb_text_small((OLED_W - text_width_small("Volume")) / 2, 2, "Volume", 12);
        int x0 = 28, w = OLED_W - 2 * x0;
        fb_rect(x0, 20, w, 1, 6); fb_rect(x0, 38, w, 1, 6); fb_rect(x0, 20, 1, 19, 6); fb_rect(x0 + w - 1, 20, 1, 19, 6);
        for (int t = 1; t < 10; ++t) fb_rect(x0 + w * t / 10, 36, 1, 2, 4);
        if (overlay_volume > 0) fb_rect(x0 + 2, 22, (w - 4) * overlay_volume / 100, 15, 15);
        char b[16];
        if (overlay_volume < 0) snprintf(b, sizeof b, "Muted"); else snprintf(b, sizeof b, "%d %%", overlay_volume);
        fb_text_small((OLED_W - text_width_small(b)) / 2, 46, b, 15);
        ssd1322_flush();
        return;
    }
    if (ui_overlay_active(now)) {
        // Overlay: large first line, small second line, centred.
        fb_text_small((OLED_W - text_width_small(overlay_top)) / 2, 14, overlay_top, 15);
        fb_text_small((OLED_W - text_width_small(overlay_bottom)) / 2, 34, overlay_bottom, 10);
        ssd1322_flush();
        return;
    }
    if (v->rtc_ok) {
        snprintf(line, sizeof line, "%02u:%02u", v->local.hour, v->local.minute);
        int x = (OLED_W - text_width_big(line)) / 2 - 12;
        fb_text_big(x, 0, line);
        snprintf(line, sizeof line, "%02u", v->local.second);
        fb_text_small(x + text_width_big("00:00") + 6, 18, line, 8);
        snprintf(line, sizeof line, "%s %02u.%02u.%04u", weekday_name(v->local.weekday), v->local.day, v->local.month, v->local.year);
    } else snprintf(line, sizeof line, "RTC not responding");
    fb_text_small(0, 37, line, v->rtc_osf ? 6 : 15);
    if (v->climate) {
        if (v->humidity_valid) snprintf(line, sizeof line, "%.1fC %.0f%%", v->celsius, v->humidity);
        else snprintf(line, sizeof line, "%.1fC", v->celsius);
        fb_text_small(OLED_W - text_width_small(line), 37, line, 12);
    }
    if (v->playing && v->playing[0]) snprintf(line, sizeof line, "> %s", v->playing);
    else if (v->rtc_osf) snprintf(line, sizeof line, "Time not set");
    else snprintf(line, sizeof line, "%s", v->network ? v->network : "");
    fb_text_small(0, 51, line, 7);
    if (v->climate && v->hpa > 300.0f) {
        snprintf(line, sizeof line, "%.0f hPa", v->hpa);
        fb_text_small(OLED_W - text_width_small(line), 51, line, 8);
    }
    ssd1322_flush();
}
