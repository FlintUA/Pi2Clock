#include "settings.h"
#include "quiet.h"
#include "led_level.h"
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "pico/stdlib.h"
#include "pico/flash.h"
#include "hardware/flash.h"
#include "hardware/sync.h"

// Flash map at the end of the 4 MiB chip, the same as G1 (4 KiB sectors):
//   -15..-8: voice commands taught by the user, one sector per command (main.c, 0.15.0)
//   -6, -5: G2 settings A/B slots (the newer valid record wins, writes alternate)
//   -4:     unused by G2 (G1 keeps its legacy record there)
//   -3, -2: Pico SDK BTstack flash banks, reserved for Bluetooth
//   -1:     RP2350-E10 UF2 workaround: the bootrom ERASES it on every UF2 copy. 0.1.0/0.1.1
//           kept the settings there, so every UF2 update reset them.
#define SLOT_OFFSET(i) (PICO_FLASH_SIZE_BYTES - (6u - (i)) * FLASH_SECTOR_SIZE)
#define SETTINGS_MAGIC 0x33533247u   // "G2S3": sequence number, size = end of the data

typedef struct { uint32_t magic, size, sequence, crc; g2_settings_t data; } record_t;
#define RECORD_PAGES 8u                 // 2 KB (0.12.3: names; 1 KB since 0.9.4, 512 B before), the slot sector is 4 KB
_Static_assert(sizeof(record_t) <= FLASH_PAGE_SIZE * RECORD_PAGES, "settings record must stay small");
_Static_assert(offsetof(g2_settings_t, timer_s) >= 103u, "0.1.2 fields (103 bytes) must keep their offsets");
_Static_assert(offsetof(g2_settings_t, alarms) == 112u, "0.2 fields (112 bytes) must keep their offsets");

// Layout of 0.3.x / 0.4.0 records: five alarms. Converted on load (0.4.1 has ten).
typedef struct {
    char wifi_ssid[33];
    char wifi_password[65];
    uint8_t volume, oled_flip, oled_contrast, touch_polarity, led_brightness;
    uint32_t timer_s[2];
    alarm_entry_t alarms[5];
    uint8_t alarm_volume, alarm_ramp;
    birthday_t birthdays[CLOCK_BIRTHDAY_COUNT];
    uint8_t ui_lang;
} settings_five_alarms_t;
_Static_assert(offsetof(settings_five_alarms_t, alarms) == offsetof(g2_settings_t, alarms), "common prefix");
_Static_assert(CLOCK_ALARM_COUNT >= 5u, "five-alarm records must fit");
_Static_assert(sizeof(settings_five_alarms_t) < offsetof(g2_settings_t, ui_lang), "the two layouts must not overlap");

// Record schemas. G2S2 (0.1.2 - 0.4.5) stored sizeof(g2_settings_t) including the padding at the end
// of the struct, so a field appended later could sit in bytes an older version had saved as padding:
// 0.4.5's clock_face read 0 (classic) from 0.4.2-0.4.4 records instead of its default. G2S3 (0.4.6)
// stores the real end of the data (SETTINGS_DATA_END), so appended fields always lie beyond it.
// From a G2S2 record with ten alarms only the fields up to font_smooth are taken.
#define SETTINGS_MAGIC_V2 0x32533247u   // "G2S2"
#define END_OF(field) (offsetof(g2_settings_t, field) + sizeof(((g2_settings_t *)0)->field))

static uint32_t crc32(const void *p, size_t n) {
    const uint8_t *b = p; uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *b++; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u)); }
    return ~c;
}
// The CRC covers the stored size, so a shorter record from an older version stays readable.
static uint32_t record_crc(const record_t *r) { return crc32(&r->sequence, sizeof r->sequence) ^ crc32(&r->data, r->size); }
static const record_t *slot(unsigned i) { return (const record_t *)(XIP_BASE + SLOT_OFFSET(i)); }
static bool valid(const record_t *r) {
    return (r->magic == SETTINGS_MAGIC || r->magic == SETTINGS_MAGIC_V2) && r->size >= 103u &&
           r->size <= sizeof(g2_settings_t) && r->crc == record_crc(r);
}

static int newest = -1;     // slot holding the loaded record
static uint32_t sequence;

void settings_defaults(g2_settings_t *s) {
    memset(s, 0, sizeof *s);
    s->volume = 30; s->oled_flip = 1; s->oled_contrast = 0x9F; s->touch_polarity = 0; s->led_brightness = 20;
    s->timer_s[0] = 5u * 60u; s->timer_s[1] = 15u * 60u;
    s->voice_msgs = 2;                          // 0.13.8: every timer action is spoken (user)
    alarm_defaults(s->alarms);
    s->alarm_volume = 50; s->alarm_ramp = 0;
    s->clock_face = 2;
    s->chime_mode = 1; s->chime_melody = 0; s->chime_half = 0; s->chime_volume = 40;
    s->quiet_on = 1; s->quiet_start = 22u * 60u; s->quiet_end = 7u * 60u;
    s->music_mode = 1;                          // shuffle, as the player opened before 0.7.0
    memcpy(s->quiet_actions, quiet_default_actions, sizeof s->quiet_actions);
    s->oled_contrast_night = 3 * 16 - 1; s->led_brightness_night = 10;   // 3 of 16, 10 %
    s->oled_shift = 1;
    s->bt_volume = 15;
    s->bt_route[0] = 1; s->bt_route[1] = 1;     // music and the chime to the speaker; alarm and timer on the clock
    birthday_defaults(s->birthdays);
    s->led_level = led_level_from_percent(s->led_brightness);              // 0.14.0
    s->led_level_night = led_level_from_percent(s->led_brightness_night);
    s->led_night_start = 22u * 60u; s->led_night_end = 7u * 60u;
    s->exact_hour = 1;                          // 0.14.7: older records keep the word, as before
    s->quiet_off_start = 22u * 60u; s->quiet_off_end = 8u * 60u; s->quiet_off_days = 0x60;   // 0.15.7
}

bool settings_load(g2_settings_t *s) {
    newest = -1; sequence = 0;
    for (unsigned i = 0; i < 2; ++i)
        if (valid(slot(i)) && (newest < 0 || (int32_t)(slot(i)->sequence - sequence) > 0)) { newest = (int)i; sequence = slot(i)->sequence; }
    if (newest < 0) { settings_defaults(s); return false; }
    settings_defaults(s);
    const record_t *r = slot((unsigned)newest);
    if (r->size > offsetof(g2_settings_t, alarms) && r->size <= sizeof(settings_five_alarms_t)) {
        // 0.3 / 0.4.0 record: five alarms; the fields after them move.
        settings_five_alarms_t old;
        memcpy(&old, s, offsetof(settings_five_alarms_t, alarms));
        memcpy(old.alarms, s->alarms, sizeof old.alarms);
        old.alarm_volume = s->alarm_volume; old.alarm_ramp = s->alarm_ramp;
        memcpy(old.birthdays, s->birthdays, sizeof old.birthdays);
        old.ui_lang = s->ui_lang;
        memcpy(&old, &r->data, r->size);
        memcpy(s, &old, offsetof(settings_five_alarms_t, alarms));
        memcpy(s->alarms, old.alarms, sizeof old.alarms);
        s->alarm_volume = old.alarm_volume; s->alarm_ramp = old.alarm_ramp;
        memcpy(s->birthdays, old.birthdays, sizeof old.birthdays);
        s->ui_lang = old.ui_lang;
        printf("[SETTINGS] record with five alarms converted (%lu bytes)\n", (unsigned long)r->size);
    } else if (r->magic == SETTINGS_MAGIC_V2 && r->size > sizeof(settings_five_alarms_t)) {
        memcpy(s, &r->data, END_OF(font_smooth));        // padding after it is not data (see above)
    } else memcpy(s, &r->data, r->size);
    if (r->size < END_OF(quiet_off_days)) {       // before 0.15.7: the days off keep the one window
        s->quiet_off_start = s->quiet_start; s->quiet_off_end = s->quiet_end; s->quiet_off_days = 0x60;
    }
    if (r->size < END_OF(led_night_end)) {       // before 0.14.0: levels from the percents, night = quiet hours
        s->led_level = led_level_from_percent(s->led_brightness);
        s->led_level_night = led_level_from_percent(s->led_brightness_night < 10 ? 10 : s->led_brightness_night);
        s->led_night_start = s->quiet_start < 1440u ? s->quiet_start : 22u * 60u;
        s->led_night_end = s->quiet_end < 1440u ? s->quiet_end : 7u * 60u;
    }
    for (unsigned i = 0; i < CLOCK_ALARM_COUNT; ++i) {
        alarm_entry_t d[CLOCK_ALARM_COUNT];
        if (!alarm_entry_valid(&s->alarms[i])) { alarm_defaults(d); s->alarms[i] = d[i]; }
    }
    for (unsigned i = 0; i < CLOCK_BIRTHDAY_COUNT; ++i)
        if (!birthday_valid(&s->birthdays[i])) s->birthdays[i] = (birthday_t){.month = 1, .day = 1, .hour = 9};
    if (s->alarm_volume > 100) s->alarm_volume = 100;
    if (s->ui_lang > 2) s->ui_lang = 0;
    if (s->font_smooth > 1) s->font_smooth = 0;
    if (s->clock_face > 3) s->clock_face = 2;
    if (s->chime_mode > 3) s->chime_mode = 1;
    if (s->chime_volume > 100) s->chime_volume = 40;
    if (s->music_mode > 2) s->music_mode = 0;
    s->bt_addr[sizeof s->bt_addr - 1] = 0; s->bt_name[sizeof s->bt_name - 1] = 0;
    if (s->bt_volume > 30) s->bt_volume = 15;
    for (unsigned i = 0; i < 4u; ++i) s->bt_route[i] = s->bt_route[i] ? 1 : 0;
    s->bt_auto = s->bt_auto && s->bt_addr[0] ? 1 : 0;
    for (unsigned i = 0; i < 3u; ++i) {
        s->bt_saved[i].addr[17] = 0; s->bt_saved[i].name[24] = 0;
        if (strlen(s->bt_saved[i].addr) != 17u) memset(&s->bt_saved[i], 0, sizeof s->bt_saved[i]);
    }
    if (!s->oled_contrast_night) s->oled_contrast_night = 3 * 16 - 1;
    if (s->led_brightness_night < 10 || s->led_brightness_night > 100) s->led_brightness_night = 10;
    for (unsigned i = 0; i < 5u; ++i) if (s->quiet_actions[i] > QA_NOTHING) s->quiet_actions[i] = quiet_default_actions[i];
    if (s->quiet_start >= 1440u || s->quiet_end >= 1440u) { s->quiet_start = 22u * 60u; s->quiet_end = 7u * 60u; }
    s->wifi_ssid[sizeof s->wifi_ssid - 1] = 0; s->wifi_password[sizeof s->wifi_password - 1] = 0;
    s->wifi2_ssid[sizeof s->wifi2_ssid - 1] = 0; s->wifi2_password[sizeof s->wifi2_password - 1] = 0;
    s->ap_password[sizeof s->ap_password - 1] = 0;
    if (strlen(s->ap_password) != 8u) s->ap_password[0] = 0;
    if (s->wifi_first > 1u || !(s->wifi_first ? s->wifi2_ssid : s->wifi_ssid)[0]) s->wifi_first = 0;
    if (s->wifi_mode > 2u) s->wifi_mode = 0;
    if (s->voice_msgs > 2u) s->voice_msgs = 2;
    s->exact_hour = s->exact_hour ? 1 : 0;
    if (s->quiet_off_start >= 1440u || s->quiet_off_end >= 1440u) { s->quiet_off_start = 22u * 60u; s->quiet_off_end = 8u * 60u; }
    s->quiet_off_days &= 0x7F;
    if (s->led_level > LED_LEVELS) s->led_level = led_level_from_percent(20);
    if (s->led_level_night > LED_LEVELS) s->led_level_night = led_level_from_percent(10);
    if (s->led_night_start >= 1440u || s->led_night_end >= 1440u) { s->led_night_start = 22u * 60u; s->led_night_end = 7u * 60u; }
    for (unsigned i = 0; i < CLOCK_ALARM_COUNT; ++i) s->alarm_name[i][31] = 0;
    for (unsigned i = 0; i < CLOCK_BIRTHDAY_COUNT; ++i) s->birthday_name[i][31] = 0;
    return true;
}

static uint8_t page[FLASH_PAGE_SIZE * RECORD_PAGES];
static uint32_t target;
static void write_flash(void *arg) {
    (void)arg;
    flash_range_erase(target, FLASH_SECTOR_SIZE);
    flash_range_program(target, page, sizeof page);
}

// Counts for the page's "saved" answer and for `perf` (0.13.4): saves, failed ones, longest write.
static uint32_t save_count, save_failed, save_max_us;
void settings_save_stats(uint32_t *count, uint32_t *failed, uint32_t *max_us) {
    *count = save_count; *failed = save_failed; *max_us = save_max_us;
}
void settings_save_stats_reset_max(void) { save_max_us = 0; }

static bool save_record(const g2_settings_t *s);
bool settings_save(const g2_settings_t *s) {
    uint64_t t0 = time_us_64();
    bool ok = save_record(s);
    uint32_t us = (uint32_t)(time_us_64() - t0);
    ++save_count;
    if (!ok) ++save_failed;
    if (us > save_max_us) save_max_us = us;
    return ok;
}
static bool save_record(const g2_settings_t *s) {
    unsigned to = newest == 0 ? 1u : 0u;      // never erase the slot holding the current record
    record_t r = {SETTINGS_MAGIC, SETTINGS_DATA_END, sequence + 1u, 0, *s};
    r.crc = record_crc(&r);
    memset(page, 0xFF, sizeof page);
    memcpy(page, &r, sizeof r);
    target = SLOT_OFFSET(to);
    // flash_safe_execute pauses the other core and interrupts (radio) while Flash is written.
    int rc = flash_safe_execute(write_flash, NULL, 500);
    if (rc != PICO_OK) { printf("[SETTINGS] save failed (%d)\n", rc); return false; }
    bool ok = memcmp(slot(to), &r, sizeof r) == 0;
    if (ok) { newest = (int)to; sequence = r.sequence; }
    printf("[SETTINGS] %s (slot %c, #%lu)\n", ok ? "saved" : "verify failed", ok ? 'A' + to : '?', (unsigned long)r.sequence);
    return ok;
}
