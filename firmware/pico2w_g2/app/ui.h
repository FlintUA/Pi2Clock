#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "clock_datetime.h"
#include "timers.h"
#include "timer_controls.h"
#include "alarms.h"
#include "birthday.h"

// OLED screens of the G2 firmware: clock, timers, timer editor, finished timer, overlays.
typedef struct { g2_timer_state_t state; uint32_t remaining_s, started_s, duration_s; } ui_timer_t;
typedef struct {
    bool rtc_ok, rtc_osf;              // DS3231 answered; oscillator-stop flag (time not trusted)
    ds1302_datetime_t local;           // local time (Europe/Berlin), weekday 1 = Monday
    bool climate; float celsius, humidity, hpa; bool humidity_valid;
    const char *network;               // short network/NTP state text (USB status only since 0.4.4)
    // Status strip at the bottom left (0.4.4, user choice "variant A"): Wi-Fi icon and mute icon.
    enum { UI_WIFI_NONE, UI_WIFI_CONNECTING, UI_WIFI_OK, UI_WIFI_OFFLINE, UI_WIFI_DIRECT } wifi;   // direct: 0.10.0
    uint8_t wifi_level;                // 0..3 arcs from the signal strength
    bool quiet;                        // quiet mode: crossed speaker (0.8.0)
    uint8_t bt;                        // Bluetooth speaker (0.9.1): 0 none, 1 connecting (dim), 2 connected
    const char *bt_name;               // shown beside the icon while connected (0.9.2), cut to about 60 px
    const char *status_text;           // "Нет сети", "Время не сверено" or NULL
    uint8_t clock_face;                // 0 classic (0.4.4 layout), 1 seven-segment, 2 pixel, 3 smooth (0.4.5)
    const char *music_line;            // "\uE002 003  2:41" while the player is on, else NULL
    const char *playing;               // file name or NULL
    ui_timer_t timers[G2_TIMER_COUNT]; // running/paused timers appear on the clock screen
    const char *alarm_text;            // next alarm "A 07:00" or snooze "Zz 07:03", date line middle
    bool alarm_snoozed;
    const char *notice;                // missed alarm, replaces the bottom line until acknowledged
    const char *preview_label;         // SETTINGS menu: face name shown in a box (clock face preview)
} ui_clock_t;

void ui_clock(const ui_clock_t *view);
// Redraw only the fading colon of the clock drawn last (cheap; call about 25 times a second).
void ui_clock_colon_tick(uint64_t now_ms);
void ui_overlay(const char *top, const char *bottom, uint32_t ms);   // shown over the clock
// Volume overlay with a bar; percent < 0 means muted.
void ui_overlay_volume(int percent, uint32_t ms);
void ui_overlay_level(const char *title, int percent, const char *value, uint32_t ms);   // bar with own title and value
bool ui_overlay_active(uint64_t now_ms);
void ui_splash(const char *line1, const char *line2);
void ui_timers(const ui_timer_t timers[G2_TIMER_COUNT], unsigned selected, const char *hint);
void ui_timer_editor(unsigned index, const timer_editor_t *editor);
void ui_timer_finished(unsigned index, uint32_t started_s, unsigned more_waiting, bool blink);
void ui_format_duration(char *out, unsigned size, uint32_t seconds);   // M:SS / MM:SS / H:MM:SS
// Alarm list: five alarms and the alarm-volume row (index 5), four rows visible.
// music_labels: the track shown for MUSIC alarms (0.7.0: names from the card), may be NULL.
void ui_alarm_list(const alarm_entry_t alarms[CLOCK_ALARM_COUNT], unsigned selected, unsigned volume, bool ramp,
                   const char *hint, const char *const music_labels[CLOCK_ALARM_COUNT]);
void ui_alarm_editor(const g2_alarm_editor_t *editor, bool preview, const char *hint, const char *track_label);
void ui_alarm_volume(unsigned volume, bool ramp);
void ui_alarm_ringing(unsigned slot, const char *name, uint8_t hour, uint8_t minute, unsigned volume, bool blink);
typedef struct {
    const char *title, *collection;    // file name without extension; collection name or "All music" (0.7.0)
    unsigned position, count;          // place in the play list (1-based), list size
    unsigned mode;                     // music_mode_t
    bool paused, card_error;
    uint32_t elapsed_s;
    unsigned sleep_min;                // 0 = off
    const ui_timer_t *timers;          // running timers shown at the bottom
} ui_player_t;
void ui_player(const ui_player_t *p);
void ui_birthday(unsigned index, const char *name, const birthday_t *date, unsigned age, unsigned more_waiting);

// SETTINGS menu (0.5.0). A list (selectable rows with a value at the right) or an information page.
typedef struct { const char *label, *value; } ui_menu_row_t;
typedef struct {
    const char *title, *hint;          // hint at the top right (bright when it reports something)
    bool hint_strong;
    ui_menu_row_t rows[12];           // MENU_MAX_ROWS
    unsigned count, selected, first;   // first: first row shown (information pages scroll)
    bool selectable, editing;          // editing: the selected value is being changed ("< value >")
} ui_menu_t;
void ui_menu(const ui_menu_t *m);
// Voice and signals demo (0.14.8): title and counter, the caption at double size, a hint line.
void ui_demo(const char *title, const char *counter, const char *caption, const char *hint, bool playing);
// Check → Микрофон (0.14.9): a level bar from -90 to 0 dBFS with the peak mark and two text lines; the
// speaker check as one bar per frequency (dB above the room's noise, 0..60), labels below.
void ui_mic_level(const char *title, const char *hint, float rms_db, float peak_db, const char *line1, const char *line2);
void ui_mic_chart(const char *title, const char *hint, const char *const labels[], const float db[], unsigned n, unsigned done);
// Date and time editor: dt = day, month, year, hour, minute; field = the one being changed.
void ui_menu_datetime(const char *title, const uint16_t dt[5], unsigned field, const char *field_name, const char *hint);
