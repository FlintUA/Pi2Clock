#include "leds.h"
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "board.h"
#include "ws2812.pio.h"

static PIO pio;
static uint sm;
static bool ready;
static uint8_t rgb[LED_COUNT][3];
static unsigned brightness = 20;   // 4 LEDs at full white would draw about 240 mA

void leds_init(void) {
    uint offset;
    if (!pio_claim_free_sm_and_add_program_for_gpio_range(&ws2812_program, &pio, &sm, &offset, G2_PIN_WS2812, 1, true)) {
        puts("[LED] no free PIO state machine");
        return;
    }
    ws2812_program_init(pio, sm, offset, G2_PIN_WS2812, 800000.0f, false);
    ready = true;
    leds_fill(0, 0, 0);
    leds_show();
}
void leds_set(unsigned i, uint8_t r, uint8_t g, uint8_t b) { if (i < LED_COUNT) { rgb[i][0] = r; rgb[i][1] = g; rgb[i][2] = b; } }
void leds_fill(uint8_t r, uint8_t g, uint8_t b) { for (unsigned i = 0; i < LED_COUNT; ++i) leds_set(i, r, g, b); }
void leds_brightness(unsigned p) { brightness = p > 100 ? 100 : p; }
unsigned leds_get_brightness(void) { return brightness; }
void leds_show(void) {
    if (!ready) return;
    for (unsigned i = 0; i < LED_COUNT; ++i) {
        uint32_t r = rgb[i][0] * brightness / 100u, g = rgb[i][1] * brightness / 100u, b = rgb[i][2] * brightness / 100u;
        pio_sm_put_blocking(pio, sm, (g << 24) | (r << 16) | (b << 8));   // WS2812 order: G, R, B
    }
    sleep_us(80);
}
