#include "leds.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "ws2812.pio.h"

#define PIN_LED 2
static PIO pio;
static uint sm;
static bool ready;
static uint8_t rgb[LED_COUNT][3];
static unsigned brightness = 20;        // percent; 4 LEDs at full white would draw about 240 mA
static enum { FX_NONE, FX_TEST, FX_RAINBOW, FX_PULSE } fx;
static unsigned fx_step;
static uint64_t fx_next_ms;

void leds_init(void) {
    uint offset;
    // Any PIO block with a free state machine (I2S and CYW43 also use PIO).
    if (!pio_claim_free_sm_and_add_program_for_gpio_range(&ws2812_program, &pio, &sm, &offset, PIN_LED, 1, true)) {
        puts("[LED] no free PIO state machine");
        return;
    }
    ws2812_program_init(pio, sm, offset, PIN_LED, 800000.0f, false);
    ready = true;
    leds_fill(0, 0, 0);
    leds_show();
}

void leds_set(unsigned i, uint8_t r, uint8_t g, uint8_t b) {
    if (i < LED_COUNT) { rgb[i][0] = r; rgb[i][1] = g; rgb[i][2] = b; }
}
void leds_fill(uint8_t r, uint8_t g, uint8_t b) { for (unsigned i = 0; i < LED_COUNT; ++i) leds_set(i, r, g, b); }
void leds_brightness(unsigned p) { brightness = p > 100 ? 100 : p; }
unsigned leds_get_brightness(void) { return brightness; }

void leds_show(void) {
    if (!ready) return;
    for (unsigned i = 0; i < LED_COUNT; ++i) {
        uint32_t r = rgb[i][0] * brightness / 100u, g = rgb[i][1] * brightness / 100u, b = rgb[i][2] * brightness / 100u;
        pio_sm_put_blocking(pio, sm, (g << 24) | (r << 16) | (b << 8));   // WS2812 order: G, R, B
    }
    sleep_us(80);   // reset/latch gap
}

static void wheel(unsigned pos, uint8_t *r, uint8_t *g, uint8_t *b) {
    pos &= 255u;
    if (pos < 85) { *r = (uint8_t)(255 - pos * 3); *g = (uint8_t)(pos * 3); *b = 0; }
    else if (pos < 170) { pos -= 85; *r = 0; *g = (uint8_t)(255 - pos * 3); *b = (uint8_t)(pos * 3); }
    else { pos -= 170; *r = (uint8_t)(pos * 3); *g = 0; *b = (uint8_t)(255 - pos * 3); }
}

void leds_test_start(void) {
    fx = FX_TEST; fx_step = 0; fx_next_ms = 0;
    printf("[LED] test at %u %% brightness: LED1..4 red, green, blue one by one, then all white, then a chase\n", brightness);
}

void leds_effect(const char *name) {
    fx_step = 0; fx_next_ms = 0;
    if (!strcmp(name, "rainbow")) fx = FX_RAINBOW;
    else if (!strcmp(name, "pulse")) fx = FX_PULSE;
    else { fx = FX_NONE; leds_fill(0, 0, 0); leds_show(); }
    printf("[LED] effect %s\n", name);
}

void leds_service(void) {
    if (!ready || fx == FX_NONE) return;
    uint64_t now = to_ms_since_boot(get_absolute_time());
    if (now < fx_next_ms) return;
    if (fx == FX_TEST) {
        static const uint8_t col[3][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
        static const char *names[3] = {"red", "green", "blue"};
        unsigned s = fx_step++;
        leds_fill(0, 0, 0);
        if (s < LED_COUNT * 3) {
            unsigned led = s / 3, c = s % 3;
            leds_set(led, col[c][0], col[c][1], col[c][2]);
            printf("[LED] LED%u %s\n", led + 1, names[c]);
            fx_next_ms = now + 700;
        } else if (s == LED_COUNT * 3) {
            leds_fill(255, 255, 255);
            puts("[LED] all white");
            fx_next_ms = now + 1500;
        } else if (s < LED_COUNT * 3 + 1 + 3 * LED_COUNT) {
            leds_set((s - LED_COUNT * 3 - 1) % LED_COUNT, 255, 160, 0);
            fx_next_ms = now + 200;
        } else {
            fx = FX_NONE;
            puts("[LED] test done");
        }
        leds_show();
    } else if (fx == FX_RAINBOW) {
        for (unsigned i = 0; i < LED_COUNT; ++i) { uint8_t r, g, b; wheel(fx_step + i * 64u, &r, &g, &b); leds_set(i, r, g, b); }
        fx_step += 2; fx_next_ms = now + 20; leds_show();
    } else if (fx == FX_PULSE) {
        // Slow breathing in amber, about 2 s per cycle (a calm notification).
        unsigned t = fx_step++ % 100u, level = t < 50 ? t * 5 : (99 - t) * 5;
        leds_fill((uint8_t)level, (uint8_t)(level * 6 / 10), 0);
        fx_next_ms = now + 20; leds_show();
    }
}
