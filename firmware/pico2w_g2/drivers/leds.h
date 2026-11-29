#pragma once
#include <stdint.h>
// Four WS2812 on GP2 via the 74AHCT125. Colours are scaled by the brightness cap (percent).
#define LED_COUNT 4
void leds_init(void);
void leds_set(unsigned index, uint8_t r, uint8_t g, uint8_t b);
void leds_fill(uint8_t r, uint8_t g, uint8_t b);
void leds_brightness(unsigned percent);
unsigned leds_get_brightness(void);
void leds_show(void);
