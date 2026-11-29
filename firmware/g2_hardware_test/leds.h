#pragma once
#include <stdbool.h>
#include <stdint.h>

// Four WS2812 on GP2 through the 74AHCT125 (HARDWARE.md 4.6). Brightness is capped in software.
#define LED_COUNT 4
void leds_init(void);
void leds_set(unsigned index, uint8_t r, uint8_t g, uint8_t b);
void leds_fill(uint8_t r, uint8_t g, uint8_t b);
void leds_show(void);                 // sends the frame (about 120 us), then >= 50 us reset
void leds_brightness(unsigned percent);
unsigned leds_get_brightness(void);
void leds_test_start(void);           // sequence: each LED R, G, B, then all white, then a chase
void leds_effect(const char *name);   // "rainbow", "pulse", "off"
void leds_service(void);
