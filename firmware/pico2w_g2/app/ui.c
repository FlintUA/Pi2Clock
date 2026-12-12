#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "pico/stdlib.h"
#include "ssd1322.h"
#include "i18n.h"
#include "calendar.h"

static char overlay_top[40], overlay_bottom[40];
static uint64_t overlay_until_ms;
static int overlay_volume = -2;   // -2: text overlay, -1: muted, 0..100: bar

static int text_width_small(const char *s) { return fb_text_width_small(s); }   // UTF-8 aware
static int text_width_big(const char *s) { return fb_text_width_big(s); }

void ui_overlay(const char *top, const char *bottom, uint32_t ms) {
    snprintf(overlay_top, sizeof overlay_top, "%s", top ? top : "");
    snprintf(overlay_bottom, sizeof overlay_bottom, "%s", bottom ? bottom : "");
    overlay_until_ms = to_ms_since_boot(get_absolute_time()) + ms;
    overlay_volume = -2;
}

void ui_overlay_volume(int percent, uint32_t ms) {
    ui_overlay(T(T_VOLUME), "", ms);
    overlay_volume = percent < 0 ? -1 : percent > 100 ? 100 : percent;
}
void ui_overlay_level(const char *title, int percent, const char *value, uint32_t ms) {
    ui_overlay(title, value, ms);
    overlay_volume = percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

bool ui_overlay_active(uint64_t now_ms) { return overlay_until_ms && now_ms < overlay_until_ms; }

static void volume_bar(int x0, int y, int w, int percent) {
    fb_rect(x0, y, w, 1, 6); fb_rect(x0, y + 18, w, 1, 6); fb_rect(x0, y, 1, 19, 6); fb_rect(x0 + w - 1, y, 1, 19, 6);
    for (int t = 1; t < 10; ++t) fb_rect(x0 + w * t / 10, y + 16, 1, 2, 4);
    if (percent > 0) fb_rect(x0 + 2, y + 2, (w - 4) * percent / 100, 15, 15);
}

static void centered(int y, const char *text, uint8_t grey) { fb_text_small((OLED_W - text_width_small(text)) / 2, y, text, grey); }

void ui_splash(const char *line1, const char *line2) {
    fb_clear(0);
    fb_text_small((OLED_W - text_width_small(line1)) / 2, 18, line1, 15);
    fb_text_small((OLED_W - text_width_small(line2)) / 2, 34, line2, 7);
    ssd1322_flush();
}

// ---- Status icons (13x9 and 9x9, drawn with pixels: the same in both font styles) ------------
static const char *const wifi_rows[9] = {
    "...#######...", ".##.......##.", "#...#####...#", "..##.....##..", ".#...###...#.",
    "....#...#....", "......#......", ".....###.....", "......#......"};
static const uint8_t wifi_arc[9] = {3, 3, 3, 2, 2, 1, 0, 0, 0};   // row -> arc (0 = dot)

// Returns the x after the icon. level: lit arcs; dim: the whole icon dim (offline).
static int icon_wifi(int x, int y, unsigned level, bool dim, bool crossed) {
    for (int r = 0; r < 9; ++r)
        for (int c = 0; c < 13; ++c)
            if (wifi_rows[r][c] == '#') fb_pixel(x + c, y + r, dim ? 4 : wifi_arc[r] <= level ? 15 : 3);
    if (crossed)
        for (int d = 0; d < 5; ++d) { fb_pixel(x + 9 + d, y + 4 + d, 15); fb_pixel(x + 13 - d, y + 4 + d, 15); }
    return x + 16;
}

static int icon_muted(int x, int y) {                 // speaker with a cross
    static const char *const rows[9] = {
        "...#.....", "..##.....", "####.#..#", "####..##.", "####..##.", "####.#..#", "..##.....",
        "...#.....", "........."};
    y += 2;                          // 0.9.6 (user): the whole icon 2 px lower, the cross as before on the speaker
    for (int r = 0; r < 9; ++r)
        for (int c = 0; c < 9; ++c)
            if (rows[r][c] == '#') fb_pixel(x + c, y + r, 12);
    return x + 12;
}

static int icon_bt(int x, int y, bool dim) {           // the Bluetooth rune
    static const char *const rows[9] = {
        "...#...", "...##..", ".#.#.#.", "..###..", "...#...", "..###..", ".#.#.#.", "...##..", "...#..."};
    for (int r = 0; r < 9; ++r)
        for (int c = 0; c < 7; ++c)
            if (rows[r][c] == '#') fb_pixel(x + c, y + r, dim ? 4 : 12);
    return x + 10;
}

// The colon blinks: on for one second, off for the next (0.5 Hz). History: 0.4.7 blinked once per
// second, 0.4.8 faded smoothly, 0.4.9 faded at 0.5 Hz; the user chose hard on/off at 0.5 Hz
// (2026-11-30). It follows the RTC seconds (on in even seconds): every frame notes when the RTC
// second changed, and the colon tick between frames counts on from there.
static uint8_t anchor_second = 0xFF;
static uint64_t anchor_ms;
static void colon_anchor(const ui_clock_t *v, uint64_t now) {
    if (!v->rtc_ok) return;
    if (v->local.second != anchor_second) { anchor_second = v->local.second; anchor_ms = now; }
}
static uint8_t colon_grey(uint64_t now) {
    if (anchor_second == 0xFF) return (now / 1000u) % 2u ? 0 : 15;
    uint64_t s = anchor_second + (now > anchor_ms ? (now - anchor_ms) / 1000u : 0u);
    return s % 2u ? 0 : 15;
}
// Only a change of the colon is sent to the OLED (two small updates per two seconds).
void ui_clock_colon_tick(uint64_t now) {
    static uint8_t last = 0xFF;
    uint8_t g = colon_grey(now);
    if (g != last && fb_time_colon_refresh(g)) last = g;
}

// A line that is brightest in the middle and fades towards both ends (user choice 2026-11-30).
static void fade_line(int x0, int y0, int len, bool vertical, unsigned max_grey) {
    for (int i = 0; i < len; ++i) {
        int d = 2 * i - (len - 1);                     // -(len-1) .. len-1
        unsigned a = (unsigned)(len - 1 - (d < 0 ? -d : d));   // 0 at the ends .. len-1 in the middle
        unsigned g = max_grey * a * a / (unsigned)((len - 1) * (len - 1));
        if (g) fb_pixel(vertical ? x0 : x0 + i, vertical ? y0 + i : y0, (uint8_t)g);
    }
}

static void bottom_icons_and(int *bx, const ui_clock_t *v, uint64_t now);

// Large layout (0.4.5): time 46 px high at the left; a fading vertical line; date with the week
// number, the full weekday, then timers / music / seconds; under a fading line the status icons
// with the next alarm or a problem, and the indoor climate at the right.
// Clock face preview in the SETTINGS menu (0.5.0): the chosen face with its name in a box at the bottom.
static const char *clock_label;
static void clock_flush(void) {
    if (clock_label && clock_label[0]) {
        char t[48];
        snprintf(t, sizeof t, "< %s >", clock_label);
        int w = text_width_small(t) + 12, x = (OLED_W - w) / 2;
        fb_rect(x, 50, w, 14, 0);
        fb_rect(x, 50, w, 1, 7); fb_rect(x, 63, w, 1, 7); fb_rect(x, 50, 1, 14, 7); fb_rect(x + w - 1, 50, 1, 14, 7);
        fb_text_small(x + 6, 51, t, 15);
    }
    ssd1322_flush();
}

// The clock screens keep 2 pixels free at the left and right edge, so the burn-in shift (0.8.5) can move
// them both ways without cutting anything (0.8.4 cut "гПа").
#define EDGE 2
static void clock_large(const ui_clock_t *v, uint64_t now) {
    char line[64], t[8];
    int face = v->clock_face;
    if (v->rtc_ok) snprintf(t, sizeof t, "%02u:%02u", v->local.hour, v->local.minute);
    else snprintf(t, sizeof t, "--:--");
    // the block (time, gap, a column of 15 characters) is centred: equal margins left and right
    int block = fb_clock_width("00:00") + 11 + 15 * fb_small_w(), x0 = (OLED_W - block) / 2;
    if (x0 < 0) x0 = 0;
    int end = v->rtc_ok ? fb_time(face, x0, 1, t, v->rtc_osf ? 7 : 15, v->rtc_osf ? 7 : colon_grey(now)) :
                          x0 + fb_clock_width("00:00");
    if (!v->rtc_ok) fb_rect(x0, 23, end - x0, 2, 6);
    int sx = end + 4, rx = sx + 7;
    fade_line(sx, 1, 48, true, 11);
    fade_line(EDGE, 50, OLED_W - 2 * EDGE, false, 7);
    // right column
    if (v->rtc_ok) {
        snprintf(line, sizeof line, "%02u.%02u.%04u (%u)", v->local.day, v->local.month, v->local.year,
                 calendar_iso_week(v->local.year, v->local.month, v->local.day));
        fb_text_small(rx, -1, line, 15);
        fb_text_small(rx, 11, i18n_weekday_full(v->local.weekday), 12);
    }
    const char *items[3]; uint8_t greys[3]; int n = 0;
    static char tl[G2_TIMER_COUNT][24];
    for (unsigned i = 0; i < G2_TIMER_COUNT && n < 2; ++i) {
        const ui_timer_t *tm = &v->timers[i];
        if (tm->state != G2_TIMER_RUNNING && tm->state != G2_TIMER_PAUSED) continue;
        char d[16];
        ui_format_duration(d, sizeof d, tm->remaining_s);
        snprintf(tl[i], sizeof tl[i], "T%u %s%s", i + 1, d, tm->state == G2_TIMER_PAUSED ? " ||" : "");
        items[n] = tl[i]; greys[n++] = 15;
    }
    if (n < 2 && v->music_line) { items[n] = v->music_line; greys[n++] = 12; }
    static char sec[8];
    if (n == 0 && v->rtc_ok) { snprintf(sec, sizeof sec, ":%02u", v->local.second); items[n] = sec; greys[n++] = 8; }
    for (int i = 0; i < n; ++i) fb_text_small(rx, 23 + 12 * i, items[i], greys[i]);
    // bottom row
    if (v->notice && v->notice[0]) { fb_text_small(EDGE, 52, v->notice, 15); clock_flush(); return; }
    int bx = EDGE;
    bottom_icons_and(&bx, v, now);
    const char *left = !v->rtc_ok ? T(T_RTC_FAIL) : v->rtc_osf ? T(T_TIME_NOT_SET) :
                       v->status_text ? v->status_text : v->alarm_text;
    uint8_t lg = (!v->rtc_ok || v->rtc_osf || v->status_text) ? 9 : v->alarm_snoozed ? 15 : 11;
    if (left && left[0]) fb_text_small(bx, 52, left, lg);
    int left_end = bx + (left ? text_width_small(left) : 0);
    if (v->climate) {
        char hpa[24];
        if (v->humidity_valid) snprintf(line, sizeof line, "%.1f°C %.0f%%", v->celsius, v->humidity);
        else snprintf(line, sizeof line, "%.1f°C", v->celsius);
        snprintf(hpa, sizeof hpa, T(T_HPA), v->hpa);
        size_t l = strlen(line);
        if (v->hpa > 300.0f && left_end + text_width_small(line) + text_width_small(hpa) + 2 * fb_small_w() <= OLED_W - EDGE)
            snprintf(line + l, sizeof line - l, " %s", hpa);                 // pressure only when it fits
        int w = text_width_small(line);
        if (left_end + fb_small_w() <= OLED_W - EDGE - w) fb_text_small(OLED_W - EDGE - w, 52, line, 12);
    }
    clock_flush();
}

void ui_clock(const ui_clock_t *v) {
    char line[48];
    clock_label = v->preview_label;
    uint64_t now = to_ms_since_boot(get_absolute_time());
    colon_anchor(v, now);
    fb_clear(0);
    if (ui_overlay_active(now) && overlay_volume >= -1) {
        // Volume: label, a bar with 10 % ticks, the number (or "Muted") below.
        centered(2, overlay_top, 12);             // "Громкость" or "Громкость колонки" (0.9.3)
        volume_bar(28, 20, OLED_W - 56, overlay_volume);
        char b[40];
        if (overlay_bottom[0]) snprintf(b, sizeof b, "%s", overlay_bottom);
        else if (overlay_volume < 0) snprintf(b, sizeof b, "%s", T(T_MUTED)); else snprintf(b, sizeof b, "%d %%", overlay_volume);
        fb_text_small((OLED_W - text_width_small(b)) / 2, 46, b, 15);
        clock_flush();
        return;
    }
    if (ui_overlay_active(now)) {
        // Overlay: large first line, small second line, centred.
        fb_text_small((OLED_W - text_width_small(overlay_top)) / 2, 14, overlay_top, 15);
        fb_text_small((OLED_W - text_width_small(overlay_bottom)) / 2, 34, overlay_bottom, 10);
        clock_flush();
        return;
    }
    if (v->clock_face) { clock_large(v, now); return; }
    if (v->rtc_ok) {
        snprintf(line, sizeof line, "%02u:%02u", v->local.hour, v->local.minute);
        // time and seconds centred together (equal margins, user request 2026-11-30)
        int x = (OLED_W - (text_width_big("00:00") + 5 + 2 * fb_mid_w())) / 2;
        fb_time(0, x, 0, line, 15, colon_grey(now));
        snprintf(line, sizeof line, "%02u", v->local.second);
        // seconds in medium digits, bottom-aligned with the big time (larger since 0.4.3, user request)
        fb_text_mid(x + text_width_big("00:00") + 5, fb_big_bottom() - fb_mid_bottom(), line, 9);
        snprintf(line, sizeof line, "%s %02u.%02u.%04u", i18n_weekday(v->local.weekday), v->local.day, v->local.month, v->local.year);
    } else snprintf(line, sizeof line, "%s", T(T_RTC_FAIL));
    fb_text_small(EDGE, 37, line, v->rtc_osf ? 6 : 15);
    if (v->climate) {
        if (v->humidity_valid) snprintf(line, sizeof line, "%.1f°C %.0f%%", v->celsius, v->humidity);
        else snprintf(line, sizeof line, "%.1f°C", v->celsius);
        fb_text_small(OLED_W - EDGE - text_width_small(line), 37, line, 12);
    }
    if (v->alarm_text && v->alarm_text[0]) {     // between the date (14 chars) and the climate (9 chars)
        int cw = fb_small_w(), w = text_width_small(v->alarm_text), x = 14 * cw + (OLED_W - 23 * cw - w) / 2;
        fb_text_small(x < 14 * cw + 4 ? 14 * cw + 4 : x, 37, v->alarm_text, v->alarm_snoozed ? 15 : 10);
    }
    char timers_line[48] = "";
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) {
        const ui_timer_t *t = &v->timers[i];
        if (t->state != G2_TIMER_RUNNING && t->state != G2_TIMER_PAUSED) continue;
        char d[16];
        ui_format_duration(d, sizeof d, t->remaining_s);
        size_t n = strlen(timers_line);
        snprintf(timers_line + n, sizeof timers_line - n, "%sT%u %s%s", n ? "  " : "", i + 1, d, t->state == G2_TIMER_PAUSED ? " ||" : "");
    }
    if (v->notice && v->notice[0]) {             // missed alarm: until any key is touched
        fb_text_small(EDGE, 51, v->notice, 15);
        clock_flush();
        return;
    }
    // Bottom line: status icons, then timers / music / a problem in words; pressure at the right.
    int bx = EDGE;
    bottom_icons_and(&bx, v, now);
    uint8_t grey = 15;
    if (timers_line[0]) snprintf(line, sizeof line, "%s", timers_line);
    else if (v->playing && v->playing[0]) snprintf(line, sizeof line, "%s", v->playing);
    else if (v->rtc_osf) snprintf(line, sizeof line, "%s", T(T_TIME_NOT_SET));
    else if (v->status_text) { snprintf(line, sizeof line, "%s", v->status_text); grey = 9; }
    else line[0] = 0;
    fb_text_small(bx, 51, line, grey);
    // Pressure stays at the bottom right whenever it fits beside the left text
    // (0.2.0 hid it while a timer ran).
    int left_w = bx + text_width_small(line);
    if (v->climate && v->hpa > 300.0f) {
        snprintf(line, sizeof line, T(T_HPA), v->hpa);
        int w = text_width_small(line);
        if (left_w + text_width_small(" ") <= OLED_W - EDGE - w) fb_text_small(OLED_W - EDGE - w, 51, line, 8);
    }
    clock_flush();
}

void ui_format_duration(char *out, unsigned size, uint32_t s) {
    if (s >= 3600u) snprintf(out, size, "%lu:%02lu:%02lu", (unsigned long)(s / 3600u), (unsigned long)(s / 60u % 60u), (unsigned long)(s % 60u));
    else snprintf(out, size, "%02lu:%02lu", (unsigned long)(s / 60u), (unsigned long)(s % 60u));
}

static const char *state_text(g2_timer_state_t s) {
    return T(s == G2_TIMER_RUNNING ? T_ST_RUNNING : s == G2_TIMER_PAUSED ? T_ST_PAUSED : s == G2_TIMER_FINISHED ? T_ST_FINISHED : T_ST_STOPPED);
}

void ui_timers(const ui_timer_t t[G2_TIMER_COUNT], unsigned sel, const char *hint) {
    char line[48], d[16];
    fb_clear(0);
    const ui_timer_t *a = &t[sel];
    snprintf(line, sizeof line, T(T_TIMER_N), sel + 1);
    fb_text_small(0, 0, line, 15);
    fb_text_small(0, 14, state_text(a->state), a->state == G2_TIMER_RUNNING ? 12 : 7);
    ui_format_duration(d, sizeof d, a->remaining_s);
    fb_text_big(62, 0, d);
    if (a->state != G2_TIMER_STOPPED) {
        char s[16];
        ui_format_duration(s, sizeof s, a->started_s);
        snprintf(line, sizeof line, T(T_OF), s);
        fb_text_small(62, 37, line, 7);
    }
    // the other timer, compact, at the bottom right
    unsigned o = sel ^ 1u;
    ui_format_duration(d, sizeof d, t[o].remaining_s);
    snprintf(line, sizeof line, "T%u %s %s", o + 1, d, t[o].state == G2_TIMER_RUNNING ? ">" : t[o].state == G2_TIMER_PAUSED ? "||" : "");
    fb_text_small(OLED_W - text_width_small(line), 51, line, t[o].state == G2_TIMER_RUNNING || t[o].state == G2_TIMER_PAUSED ? 12 : 5);
    if (hint && hint[0]) fb_text_small(0, 51, hint, 9);
    ssd1322_flush();
}

void ui_timer_editor(unsigned index, const timer_editor_t *e) {
    char line[48];
    fb_clear(0);
    snprintf(line, sizeof line, T(T_TIMER_SET_N), index + 1);
    fb_text_small(0, 0, line, 15);
    snprintf(line, sizeof line, "%02u:%02u:%02u", e->hour, e->minute, e->second);
    int dw = fb_big_digit_w(), x = (OLED_W - text_width_big(line)) / 2;
    fb_text_big(x, 14, line);
    int fx = x + (int)e->field * (2 * dw + fb_big_colon_w());          // underline the edited field
    fb_rect(fx, 14 + fb_big_bottom() + 4, 2 * dw, 2, 15);
    fb_text_small(0, 51, T(e->field == TIMER_FIELD_HOUR ? T_HOURS : e->field == TIMER_FIELD_MINUTE ? T_MINUTES : T_SECONDS), 7);
    ssd1322_flush();
}

void ui_timer_finished(unsigned index, uint32_t started_s, unsigned more, bool blink) {
    char line[48], d[16];
    fb_clear(blink ? 2 : 0);
    snprintf(line, sizeof line, T(T_TIMER_N), index + 1);
    centered(4, line, 15);
    centered(20, T(T_FINISHED_BIG), 15);
    ui_format_duration(d, sizeof d, started_s);
    snprintf(line, sizeof line, T(T_DURATION_TIMER), d);
    centered(36, line, 9);
    if (more) { snprintf(line, sizeof line, T(T_MORE), more); fb_text_small(0, 51, line, 7); }
    fb_text_small(OLED_W - text_width_small(T(T_TOUCH_ANY)), 51, T(T_TOUCH_ANY), 7);
    ssd1322_flush();
}

// ---- Alarms and birthdays (0.3) --------------------------------------------------------------
static const char *sound_text(const alarm_entry_t *a, char *out, unsigned size, const char *label) {
    if (a->sound == ALARM_SOUND_MUSIC && label) snprintf(out, size, "%s", label);
    else if (a->sound == ALARM_SOUND_MUSIC) snprintf(out, size, T(T_MUSIC_N), a->track);
    else snprintf(out, size, "%s", T(a->sound == ALARM_SOUND_RANDOM ? T_RANDOM : T_SIGNAL));
    return out;
}

// Seven day letters of the language with '.' for days off ("ПВ.Ч..."); UTF-8, up to 3 bytes each.
static const char *day_letters(uint8_t mask, char *out, unsigned size) {
    const char *p = T(T_DAY_LETTERS);
    unsigned n = 0;
    for (unsigned i = 0; i < 7 && *p; ++i) {
        const char *start = p;
        utf8_next(&p);
        unsigned len = (unsigned)(p - start);
        if (n + len + 1 >= size) break;
        if (mask & (1u << i)) { memcpy(out + n, start, len); n += len; } else out[n++] = '.';
    }
    out[n] = 0;
    return out;
}

static const char *days_text(uint8_t mask, char *out, unsigned size) {
    if (mask == CLOCK_ALARM_DAYS_ALL) return T(T_DAILY);
    if (mask == CLOCK_ALARM_DAYS_WEEKDAYS) return T(T_WEEKDAYS);
    if (mask == CLOCK_ALARM_DAYS_WEEKEND) return T(T_WEEKEND);
    return day_letters(mask, out, size);
}

static void fit_text(char *out, unsigned size, const char *text, int max_w);
void ui_alarm_list(const alarm_entry_t a[CLOCK_ALARM_COUNT], unsigned sel, unsigned volume, bool ramp, const char *hint,
                   const char *const labels[CLOCK_ALARM_COUNT]) {
    char line[64], days[32], snd[100], shown[100];
    fb_clear(0);
    fb_text_small(0, 0, T(T_ALARMS), 15);
    const char *right = hint && hint[0] ? hint : T(T_HINT_ONOFF);
    fb_text_small(OLED_W - text_width_small(right), 0, right, hint && hint[0] ? 12 : 5);
    unsigned rows = CLOCK_ALARM_COUNT + 1u, first = sel > 3u ? sel - 3u : 0u;
    for (unsigned r = 0; r < 4 && first + r < rows; ++r) {
        unsigned i = first + r;
        int y = 13 + (int)r * 13 - (r == 3 ? 1 : 0);
        bool on = true;
        if (i == sel) fb_rect(0, y, OLED_W, 13, 3);
        if (i < CLOCK_ALARM_COUNT) {
            on = a[i].enabled;
            uint8_t g = i == sel ? 15 : on ? 11 : 5;
            // fixed columns (UTF-8 texts cannot be padded with printf widths)
            snprintf(line, sizeof line, "%u", i + 1);
            fb_text_small(2, y, line, g);
            fb_text_small(20, y, T(on ? T_ON : T_OFF), g);        // after "10"
            snprintf(line, sizeof line, "%02u:%02u", a[i].hour, a[i].minute);
            fb_text_small(53, y, line, g);
            fb_text_small(93, y, days_text(a[i].weekdays, days, sizeof days), g);
            fit_text(shown, sizeof shown, sound_text(&a[i], snd, sizeof snd, labels ? labels[i] : NULL), OLED_W - 147);
            fb_text_small(147, y, shown, g);
        } else {
            snprintf(line, sizeof line, T(T_ALARM_VOLUME_ROW), volume);
            if (ramp) strncat(line, T(T_FADE_SUFFIX), sizeof line - strlen(line) - 1);
            fb_text_small(2, y, line, i == sel ? 15 : 11);
        }
    }
    ssd1322_flush();
}

void ui_alarm_editor(const g2_alarm_editor_t *e, bool preview, const char *hint, const char *track_label) {
    char line[64], days[32], snd[100], shown[100];
    const alarm_entry_t *d = &e->draft;
    static const ui_text_t field_names[] = {T_F_ONOFF, T_F_HOUR, T_F_MINUTE, T_F_DAYS, T_F_DAY_EACH, T_F_SOUND, T_F_TRACK};
    fb_clear(0);
    snprintf(line, sizeof line, T(T_ALARM_N), e->slot + 1);
    fb_text_small(0, 0, line, 15);
    const char *fname = T(field_names[e->field]);
    fb_text_small(OLED_W - text_width_small(fname), 0, fname, 7);
    snprintf(line, sizeof line, "%02u:%02u", d->hour, d->minute);
    fb_text_big(4, 13, line);
    int dw = fb_big_digit_w(), uy = 13 + fb_big_bottom() + 3;
    if (e->field == G2_AE_HOUR) fb_rect(4, uy, 2 * dw, 2, 15);
    if (e->field == G2_AE_MINUTE) fb_rect(4 + 2 * dw + fb_big_colon_w(), uy, 2 * dw, 2, 15);
    int x = 150;
    // right column: on/off, days, sound; the edited one on a grey background
    fit_text(shown, sizeof shown, sound_text(d, snd, sizeof snd, track_label), OLED_W - 150);
    const char *col[3] = {T(d->enabled ? T_ON : T_OFF), day_letters(d->weekdays, days, sizeof days), shown};
    if (e->field == G2_AE_DAYS) col[1] = e->days == G2_DAYS_CUSTOM ? T(T_CUSTOM) : days_text(d->weekdays, days, sizeof days);
    else if (e->days != G2_DAYS_CUSTOM) col[1] = days_text(d->weekdays, days, sizeof days);
    int sel = e->field == G2_AE_ENABLED ? 0 : e->field == G2_AE_DAYS || e->field == G2_AE_DAY_EACH ? 1 :
              e->field == G2_AE_SOUND || e->field == G2_AE_TRACK ? 2 : -1;
    for (int r = 0; r < 3; ++r) {
        int y = 13 + r * 13;
        if (r == sel) fb_rect(x - 2, y, OLED_W - x + 2, 13, 3);
        fb_text_small(x, y, col[r], r == sel ? 15 : 9);
    }
    if (e->field == G2_AE_DAY_EACH) fb_rect(x + fb_small_w() * e->day, 38, fb_small_w(), 1, 15);   // under the day letter
    const char *bottom = hint && hint[0] ? hint :
        (e->field == G2_AE_SOUND || e->field == G2_AE_TRACK) ? T(preview ? T_HINT_STOP_LISTEN : T_HINT_LISTEN) :
        T(T_HINT_NEXT_BACK);
    fb_text_small(0, 51, bottom, hint && hint[0] ? 12 : 6);
    ssd1322_flush();
}

void ui_alarm_volume(unsigned volume, bool ramp) {
    char line[64];
    fb_clear(0);
    centered(0, T(T_ALARM_VOLUME), 12);
    volume_bar(28, 15, OLED_W - 56, (int)volume);
    snprintf(line, sizeof line, T(T_FADE_LINE), volume, T(ramp ? T_ON : T_OFF));
    centered(37, line, 15);
    fb_text_small(0, 51, T(T_HINT_FADE_SAVE), 6);
    ssd1322_flush();
}

void ui_alarm_ringing(unsigned slot, const char *name, uint8_t hour, uint8_t minute, unsigned volume, bool blink) {
    char line[48];
    fb_clear(blink ? 3 : 0);
    if (name && name[0]) snprintf(line, sizeof line, "%u — %s", slot + 1, name);     // named on the page (0.12.3; no "·" in the font)
    else snprintf(line, sizeof line, T(T_ALARM_N), slot + 1);
    centered(0, line, 15);
    snprintf(line, sizeof line, "%02u:%02u", hour, minute);
    fb_text_big((OLED_W - text_width_big(line)) / 2, 12, line);
    snprintf(line, sizeof line, "%u %%", volume);
    fb_text_small(OLED_W - text_width_small(line), 0, line, 6);
    centered(51, T(T_HINT_RINGING), 12);
    ssd1322_flush();
}

void ui_birthday(unsigned index, const char *name, const birthday_t *b, unsigned age, unsigned more) {
    char line[64];
    fb_clear(0);
    centered(4, T(T_HAPPY_BIRTHDAY), 15);
    if (name && name[0]) snprintf(line, sizeof line, "%s — %02u.%02u", name, b->day, b->month);   // 0.12.3
    else snprintf(line, sizeof line, T(T_BIRTHDAY_LINE), index + 1, b->day, b->month);
    centered(20, line, 11);
    if (age) { snprintf(line, sizeof line, T(T_TURNS), age); centered(34, line, 15); }
    if (more) { snprintf(line, sizeof line, T(T_MORE), more); fb_text_small(0, 51, line, 7); }
    fb_text_small(OLED_W - text_width_small(T(T_TOUCH_ANY)), 51, T(T_TOUCH_ANY), 7);
    ssd1322_flush();
}

// ---- Music player (0.4) -----------------------------------------------------------------------
// The longest start of `text` (whole code points, preferably up to a space) that fits max_w; the rest
// follows in `rest` (0.7.0: track names over two lines).
static void split_fit(const char *text, int max_w, char *first, unsigned size, const char **rest) {
    const char *p = text, *cut = text, *space = NULL;
    char tmp[128];
    while (*p) {
        const char *q = p;
        utf8_next(&q);
        size_t n = (size_t)(q - text);
        if (n >= sizeof tmp) break;
        memcpy(tmp, text, n); tmp[n] = 0;
        if (text_width_small(tmp) > max_w) break;
        if (*p == ' ') space = p;
        cut = p = q;
    }
    if (*cut && space && space > text) cut = space;          // break at the last space
    size_t n = (size_t)(cut - text);
    if (n >= size) n = size - 1;
    memcpy(first, text, n); first[n] = 0;
    while (*cut == ' ') ++cut;
    *rest = cut;
}

void ui_player(const ui_player_t *p) {
    char line[160], d[16];
    fb_clear(0);
    static const ui_text_t modes[] = {T_MODE_NORM, T_MODE_SHUF, T_MODE_REP1};   // lib_mode_t order
    const char *mode = T(modes[p->mode < 3 ? p->mode : 1]);
    int mw = text_width_small(mode);
    fb_text_small(OLED_W - mw, 0, mode, 11);
    fit_text(line, sizeof line, p->collection ? p->collection : T(T_MUSIC), OLED_W - mw - 2 * fb_small_w());
    fb_text_small(0, 0, line, 15);
    if (p->card_error) { centered(24, T(T_CARD_ERROR), 15); ssd1322_flush(); return; }
    snprintf(d, sizeof d, "%02lu:%02lu", (unsigned long)(p->elapsed_s / 60u % 100u), (unsigned long)(p->elapsed_s % 60u));
    int tw = text_width_big(d), title_w = OLED_W - tw - 8 - 2 * fb_small_w();
    fb_text_big(OLED_W - tw, 13, d);
    // ▶ / || and the title over two lines
    fb_text_small(0, 14, p->paused ? "||" : "▶", p->paused ? 8 : 15);
    const char *rest = "";
    split_fit(p->title ? p->title : "", title_w, line, sizeof line, &rest);
    fb_text_small(2 * fb_small_w(), 14, line, p->paused ? 9 : 15);
    if (*rest) { fit_text(line, sizeof line, rest, title_w); fb_text_small(2 * fb_small_w(), 26, line, p->paused ? 9 : 15); }
    snprintf(line, sizeof line, T(T_TRACK_OF), p->position, p->count);
    fb_text_small(2 * fb_small_w(), 38, line, 8);
    // bottom: running timers, otherwise the sleep timer
    line[0] = 0;
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) {
        const ui_timer_t *t = &p->timers[i];
        if (t->state != G2_TIMER_RUNNING && t->state != G2_TIMER_PAUSED) continue;
        ui_format_duration(d, sizeof d, t->remaining_s);
        size_t n = strlen(line);
        snprintf(line + n, sizeof line - n, "%sT%u %s%s", n ? "  " : "", i + 1, d, t->state == G2_TIMER_PAUSED ? " ||" : "");
    }
    if (line[0]) fb_text_small(0, 51, line, 15);
    char sl[32];
    if (p->sleep_min) snprintf(sl, sizeof sl, T(T_SLEEP_MIN), p->sleep_min); else snprintf(sl, sizeof sl, "%s", T(T_SLEEP_OFF));
    fb_text_small(OLED_W - text_width_small(sl), 51, sl, p->sleep_min ? 12 : 5);
    ssd1322_flush();
}

static void fit_text(char *out, unsigned size, const char *text, int max_w);
static void bottom_icons_and(int *bx, const ui_clock_t *v, uint64_t now) {
    uint64_t blink = now / 500u;
    if (v->wifi == UI_WIFI_OK) *bx = icon_wifi(*bx, 53, v->wifi_level, false, false);
    else if (v->wifi == UI_WIFI_CONNECTING) *bx = (blink & 1u) ? icon_wifi(*bx, 53, 3, false, false) : *bx + 16;
    else if (v->wifi == UI_WIFI_OFFLINE) *bx = icon_wifi(*bx, 53, 3, true, true);
    else if (v->wifi == UI_WIFI_DIRECT) {               // the clock's own network (0.10.0): "AP" beside a full icon
        *bx = icon_wifi(*bx, 53, 3, false, false) - 2;
        fb_text_small(*bx, 51, "AP", 12);
        *bx += text_width_small("AP") + fb_small_w();
    }
    if (v->bt) *bx = icon_bt(*bx, 53, v->bt == 1);   // speaker chosen: dim while connecting (0.9.1)
    if (v->bt == 2 && v->bt_name && v->bt_name[0]) {   // its name (user wish 0.9.1 test)
        char n[40];
        fit_text(n, sizeof n, v->bt_name, 60);
        fb_text_small(*bx - 2, 51, n, 8);
        *bx += text_width_small(n) + fb_small_w();
    }
    if (v->quiet) *bx = icon_muted(*bx, 53);   // quiet mode (0.8.0): the crossed speaker, nothing in normal mode
}

// ---- SETTINGS menu (0.5.0) ----------------------------------------------------------------------
// Copies at most max_w pixels of text (whole code points), with ".." when cut.
static void fit_text(char *out, unsigned size, const char *text, int max_w) {
    snprintf(out, size, "%s", text);
    if (text_width_small(out) <= max_w) return;
    const char *p = text, *keep = text;
    char tmp[96];
    for (;;) {
        const char *q = p;
        if (!*q) break;
        utf8_next(&q);
        size_t n = (size_t)(q - text);
        if (n + 3 > sizeof tmp) break;
        memcpy(tmp, text, n); memcpy(tmp + n, "..", 3);
        if (text_width_small(tmp) > max_w) break;
        keep = p = q;
    }
    size_t n = (size_t)(keep - text);
    if (n + 3 > size) n = size - 3;
    memcpy(out, text, n); memcpy(out + n, "..", 3);
}

// The caption at double size, for the camera: drawn small in the top rows, then read back from the frame
// buffer into rows y.. with 2x2 pixels (no copy: the two areas do not overlap; y must be at least 13).
// Single size if it would not fit.
static void text_x2(int y, const char *text, uint8_t grey) {
    int w = text_width_small(text);
    fb_clear(0);
    if (w * 2 > OLED_W - 4) { centered(y + 6, text, grey); return; }
    fb_text_small(0, 0, text, 15);
    int x0 = (OLED_W - 2 * w) / 2;
    for (int r = 0; r < 13; ++r) for (int x = 0; x < w; ++x) {
        uint8_t b = oled_fb[r * (OLED_W / 2) + x / 2], v = x & 1 ? b & 15 : b >> 4;
        if (v) fb_rect(x0 + 2 * x, y + 2 * r, 2, 2, (uint8_t)(v * grey / 15));
    }
    fb_rect(0, 0, OLED_W, 13, 0);
}

void ui_demo(const char *title, const char *counter, const char *caption, const char *hint, bool playing) {
    text_x2(20, caption, playing ? 15 : 10);           // first: it clears the frame
    fb_text_small(0, 0, title, 15);
    fb_text_small(OLED_W - text_width_small(counter), 0, counter, 7);
    centered(OLED_H - 12, hint, 5);
    ssd1322_flush();
}

static int db_x(float db, int x0, int w) {          // -90..0 dBFS -> x0..x0+w
    float f = (db + 90.0f) / 90.0f;
    return x0 + (int)((f < 0 ? 0 : f > 1 ? 1 : f) * (float)w);
}

void ui_mic_level(const char *title, const char *hint, float rms_db, float peak_db, const char *line1, const char *line2) {
    fb_clear(0);
    fb_text_small(0, 0, title, 15);
    if (hint && hint[0]) fb_text_small(OLED_W - text_width_small(hint), 0, hint, 5);
    const int x0 = 2, w = OLED_W - 4, y = 15;
    fb_rect(x0, y, w, 1, 6); fb_rect(x0, y + 15, w, 1, 6); fb_rect(x0, y, 1, 16, 6); fb_rect(x0 + w - 1, y, 1, 16, 6);
    for (int t = 1; t < 9; ++t) fb_rect(x0 + w * t / 9, y + 13, 1, 2, 4);       // every 10 dB
    int xr = db_x(rms_db, x0 + 2, w - 4);
    if (xr > x0 + 2) fb_rect(x0 + 2, y + 2, xr - x0 - 2, 11, 12);
    int xp = db_x(peak_db, x0 + 2, w - 4);
    if (peak_db > -90.0f) fb_rect(xp, y + 1, 2, 14, 15);
    fb_text_small(2, 36, line1, 15);
    fb_text_small(2, 50, line2, 9);
    ssd1322_flush();
}

void ui_mic_chart(const char *title, const char *hint, const char *const labels[], const float db[], unsigned n, unsigned done) {
    fb_clear(0);
    fb_text_small(0, 0, title, 15);
    if (hint && hint[0]) fb_text_small(OLED_W - text_width_small(hint), 0, hint, 5);
    if (!n) { ssd1322_flush(); return; }
    const int top = 13, h = 38, cw = OLED_W / (int)n;
    fb_rect(0, top + h, OLED_W, 1, 5);
    for (unsigned i = 0; i < n; ++i) {
        int x = (int)i * cw + 2, bw = cw - 4;
        if (i < done) {
            float f = db[i] / 60.0f;
            int bh = (int)((f < 0 ? 0 : f > 1 ? 1 : f) * (float)h);
            if (bh) fb_rect(x, top + h - bh, bw, bh, 12);
        } else fb_rect(x, top + h - 1, bw, 1, 4);
        fb_text_small(x + (bw - text_width_small(labels[i])) / 2, top + h + 1, labels[i], i < done ? 11 : 5);
    }
    ssd1322_flush();
}

void ui_menu(const ui_menu_t *m) {
    char v[100];
    fb_clear(0);
    fb_text_small(0, 0, m->title, 15);
    if (m->hint && m->hint[0]) fb_text_small(OLED_W - text_width_small(m->hint), 0, m->hint, m->hint_strong ? 15 : 5);
    unsigned first = m->first;
    if (m->selectable) first = m->selected > 3u ? m->selected - 3u : 0u;
    for (unsigned r = 0; r < 4 && first + r < m->count; ++r) {
        unsigned i = first + r;
        int y = 13 + (int)r * 13 - (r == 3 ? 1 : 0);
        bool sel = m->selectable && i == m->selected;
        if (sel) fb_rect(0, y, OLED_W, 13, m->editing ? 5 : 3);
        int lx = 2, lw = fb_text_small(lx, y, m->rows[i].label, sel ? 15 : m->selectable ? 11 : 8);
        const char *val = m->rows[i].value;
        if (!val || !val[0]) continue;
        char shown[100];
        if (sel && m->editing) snprintf(shown, sizeof shown, "< %s >", val); else snprintf(shown, sizeof shown, "%s", val);
        fit_text(v, sizeof v, shown, OLED_W - 2 - lw - 2 * fb_small_w());
        fb_text_small(OLED_W - 2 - text_width_small(v), y, v, sel ? 15 : m->selectable ? 9 : 15);
    }
    if (!m->selectable && m->count > 4) {              // scroll mark at the right edge
        int h = 48 * 4 / (int)m->count, y = 13 + (48 - h) * (int)first / (int)(m->count - 4);
        fb_rect(OLED_W - 1, y, 1, h, 6);
    }
    ssd1322_flush();
}

void ui_menu_datetime(const char *title, const uint16_t dt[5], unsigned field, const char *field_name, const char *hint) {
    char part[5][8];
    snprintf(part[0], sizeof part[0], "%02u", dt[0]);
    snprintf(part[1], sizeof part[1], "%02u", dt[1]);
    snprintf(part[2], sizeof part[2], "%04u", dt[2]);
    snprintf(part[3], sizeof part[3], "%02u", dt[3]);
    snprintf(part[4], sizeof part[4], "%02u", dt[4]);
    static const char *const sep[5] = {".", ".", "   ", ":", ""};
    fb_clear(0);
    fb_text_small(0, 0, title, 15);
    if (field_name) fb_text_small(OLED_W - text_width_small(field_name), 0, field_name, 7);
    int total = 0;
    for (int i = 0; i < 5; ++i) total += text_width_small(part[i]) + text_width_small(sep[i]);
    int x = (OLED_W - total) / 2, y = 24;
    for (int i = 0; i < 5; ++i) {
        int w = text_width_small(part[i]);
        if ((unsigned)i == field) { fb_rect(x - 2, y, w + 4, 13, 5); fb_rect(x - 2, y + 14, w + 4, 1, 15); }
        fb_text_small(x, y, part[i], (unsigned)i == field ? 15 : 9);
        x += w;
        x = fb_text_small(x, y, sep[i], 9);
    }
    if (hint && hint[0]) centered(51, hint, 7);
    ssd1322_flush();
}
