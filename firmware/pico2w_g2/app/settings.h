#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "alarm_engine.h"
#include "birthday.h"

// G2 settings in two Flash sectors (A/B, 6th and 5th from the end, as G1; schema G2S2 with
// sequence number and CRC32). Saved on request only. The last sector is never used (RP2350-E10).
typedef struct {
    char wifi_ssid[33];
    char wifi_password[65];
    uint8_t volume;          // 0..100 (software gain of the I2S output)
    uint8_t oled_flip;       // 1 = rotate 180 degrees (the prototype's module needs it)
    uint8_t oled_contrast;   // SSD1322 0xC1 value
    uint8_t touch_polarity;  // touch_polarity_t: 0 auto, 1 normal, 2 inverted
    uint8_t led_brightness;  // 0..100
    // Added in 0.2 (records from 0.1.2 are shorter; missing fields take their defaults).
    uint32_t timer_s[2];     // set durations of T1 and T2
    // Added in 0.3 (0.2 records end before these fields); ten alarms since 0.4.1 (0.3/0.4.0 records
    // with five are converted on load).
    alarm_entry_t alarms[CLOCK_ALARM_COUNT];
    uint8_t alarm_volume;    // 0..100, separate from the music volume
    uint8_t alarm_ramp;      // 1 = fade in over 10 s
    birthday_t birthdays[CLOCK_BIRTHDAY_COUNT];   // last_year is saved when a date fires
    // Added in 0.4.
    uint8_t ui_lang;         // ui_lang_t: 0 Russian (default), 1 German, 2 English
    // Added in 0.4.2 (records of 0.4.1 end before; later fields are appended the same way).
    uint8_t font_smooth;     // 0 = crisp pixel font (default), 1 = anti-aliased font
    // Added in 0.4.5.
    uint8_t clock_face;      // 0 classic layout, 1 seven-segment, 2 pixel (default), 3 smooth
    // Added in 0.6.0: hourly chime, half-hour signal, quiet hours (app/chimes.h).
    uint8_t chime_mode;      // chime_mode_t: 0 off, 1 strikes (default), 2 double beep
    uint8_t chime_melody;    // 1 = strike00.wav before the strikes
    uint8_t chime_half;      // 1 = signal at half past
    uint8_t chime_volume;    // 0..100, separate from music and alarms
    uint8_t quiet_on;        // 1 = quiet hours on (default)
    uint16_t quiet_start;    // minutes of the day (default 22:00)
    uint16_t quiet_end;      // (default 07:00)
    // Added in 0.7.0: music library on the card (app/library.h).
    uint32_t alarm_track_id[CLOCK_ALARM_COUNT];   // MUSIC alarms: the track ("collection/file" hash), 0 none
    uint32_t music_coll_id;  // collection chosen in the player, 0 = all music
    uint8_t music_mode;      // lib_mode_t: 0 in order, 1 shuffle, 2 repeat one
    // Added in 0.8.0: what each event does in quiet mode (app/quiet.h, quiet_action_t per quiet_event_t).
    uint8_t quiet_actions[5];
    // Added in 0.8.3: night brightness (night = the quiet-hours window, also when its schedule is off).
    uint8_t oled_contrast_night;   // SSD1322 0xC1 value at night
    uint8_t led_brightness_night;  // 10..100
    // Added in 0.8.4: burn-in protection.
    uint8_t oled_shift;            // 1 = shift the picture by up to 2 pixels every few minutes (default)
    // Added in 0.9.1: Bluetooth speaker (the pairing itself is kept by BTstack in its own flash bank).
    char bt_addr[18];              // chosen speaker "XX:XX:XX:XX:XX:XX", empty = none; connected at start
    char bt_name[32];
    uint8_t bt_volume;             // 0..30 (AVRCP absolute volume or PCM gain), default 15
    uint8_t bt_route[4];           // music, chime, alarm, timer: 1 = to the speaker when it is connected
    uint8_t bt_auto;               // 1 = connect the chosen speaker at start ("Отключить" clears it)
    // Added in 0.9.4: up to three more saved speakers, last used first (four in all, as in G1).
    struct { char addr[18]; char name[25]; } bt_saved[3];
    // Added in 0.10.0: a second home network, which one to use first, direct mode, the access point password.
    char wifi2_ssid[33];
    char wifi2_password[65];
    uint8_t wifi_first;            // 0: wifi_ssid, 1: wifi2_ssid
    uint8_t wifi_mode;             // 0 home networks, 1 direct, 2 Wi-Fi off (0.13.1; chosen in the menu or on the page; kept)
    char ap_password[12];          // 8 digits, made once; shown on the clock screen
    // Added in 0.12.3: names for alarms and birthdays (UTF-8, set on the phone page; empty = none).
    char alarm_name[CLOCK_ALARM_COUNT][32];
    char birthday_name[CLOCK_BIRTHDAY_COUNT][32];
    // Added in 0.13.8: spoken messages on events - 0 off, 1 important only (a timer finishing), 2 all
    // (also start, pause, resume, reset). Quiet mode keeps only what its own rules let sound.
    uint8_t voice_msgs;
    // Added in 0.14.0: LED brightness in levels 0..20 (app/led_level.h; 0 off) and their own night, not tied
    // to quiet hours (user 2026-12-12). led_brightness and led_brightness_night are no longer used.
    uint8_t led_level, led_level_night;
    uint16_t led_night_start, led_night_end;      // minutes of the day; start == end: no night
    // Added in 0.14.7: the word "ровно" after a whole hour in spoken time (user, as G1's "Exact-hour word").
    uint8_t exact_hour;                           // 1 = say it (default)
    // Added in 0.15.7: quiet hours of the nights before a day off (app/chimes.h), and which days are off.
    uint16_t quiet_off_start, quiet_off_end;      // minutes of the day (default 22:00-08:00)
    uint8_t quiet_off_days;                       // bit 0 = Monday ... bit 6 = Sunday (default Sat, Sun)
} g2_settings_t;
// The end of the stored data (no tail padding). WHEN APPENDING A FIELD, name it here.
#define SETTINGS_DATA_END (offsetof(g2_settings_t, quiet_off_days) + sizeof(((g2_settings_t *)0)->quiet_off_days))

void settings_defaults(g2_settings_t *s);
bool settings_load(g2_settings_t *s);         // false: defaults applied (empty or invalid sector)
void settings_save_stats(uint32_t *count, uint32_t *failed, uint32_t *max_us);   // 0.13.4
void settings_save_stats_reset_max(void);
bool settings_save(const g2_settings_t *s);   // erase + program; safe with the radio running
