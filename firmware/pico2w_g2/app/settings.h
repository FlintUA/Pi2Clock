#pragma once
#include <stdbool.h>
#include <stdint.h>

// G2 settings in the last 4 KiB Flash sector (schema G2S1, CRC32). Saved on request only.
typedef struct {
    char wifi_ssid[33];
    char wifi_password[65];
    uint8_t volume;          // 0..100 (software gain of the I2S output)
    uint8_t oled_flip;       // 1 = rotate 180 degrees (the prototype's module needs it)
    uint8_t oled_contrast;   // SSD1322 0xC1 value
    uint8_t touch_polarity;  // touch_polarity_t: 0 auto, 1 normal, 2 inverted
    uint8_t led_brightness;  // 0..100
} g2_settings_t;

void settings_defaults(g2_settings_t *s);
bool settings_load(g2_settings_t *s);         // false: defaults applied (empty or invalid sector)
bool settings_save(const g2_settings_t *s);   // erase + program; safe with the radio running
