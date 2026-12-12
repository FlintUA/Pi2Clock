#pragma once
#include <stdint.h>
// Four WS2812 on GP2 via the 74AHCT125. Colours are scaled by the brightness 0..255 (0.14.0; percent before).
#define LED_COUNT 4
void leds_init(void);
void leds_set(unsigned index, uint8_t r, uint8_t g, uint8_t b);
void leds_fill(uint8_t r, uint8_t g, uint8_t b);
void leds_brightness(unsigned value);   // 0..255, app/led_level.h gives the value of a level
unsigned leds_get_brightness(void);
void leds_show(void);
