#include "settings.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/flash.h"
#include "hardware/flash.h"
#include "hardware/sync.h"

#define SETTINGS_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define SETTINGS_MAGIC 0x31533247u   // "G2S1"

typedef struct { uint32_t magic, size, crc; g2_settings_t data; } record_t;
_Static_assert(sizeof(record_t) <= FLASH_PAGE_SIZE * 2, "settings record must stay small");

static uint32_t crc32(const void *p, size_t n) {
    const uint8_t *b = p; uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *b++; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u)); }
    return ~c;
}

void settings_defaults(g2_settings_t *s) {
    memset(s, 0, sizeof *s);
    s->volume = 30; s->oled_flip = 1; s->oled_contrast = 0x9F; s->touch_polarity = 0; s->led_brightness = 20;
}

bool settings_load(g2_settings_t *s) {
    const record_t *r = (const record_t *)(XIP_BASE + SETTINGS_OFFSET);
    if (r->magic != SETTINGS_MAGIC || r->size != sizeof(g2_settings_t) || r->crc != crc32(&r->data, sizeof r->data)) {
        settings_defaults(s);
        return false;
    }
    *s = r->data;
    s->wifi_ssid[sizeof s->wifi_ssid - 1] = 0; s->wifi_password[sizeof s->wifi_password - 1] = 0;
    return true;
}

static uint8_t page[FLASH_PAGE_SIZE * 2];
static void write_flash(void *arg) {
    (void)arg;
    flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SETTINGS_OFFSET, page, sizeof page);
}

bool settings_save(const g2_settings_t *s) {
    record_t r = {SETTINGS_MAGIC, sizeof(g2_settings_t), crc32(s, sizeof *s), *s};
    memset(page, 0xFF, sizeof page);
    memcpy(page, &r, sizeof r);
    // flash_safe_execute pauses the other core and interrupts (radio) while Flash is written.
    int rc = flash_safe_execute(write_flash, NULL, 500);
    if (rc != PICO_OK) { printf("[SETTINGS] save failed (%d)\n", rc); return false; }
    const record_t *check = (const record_t *)(XIP_BASE + SETTINGS_OFFSET);
    bool ok = memcmp(check, &r, sizeof r) == 0;
    puts(ok ? "[SETTINGS] saved" : "[SETTINGS] verify failed");
    return ok;
}
