#include "keys.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "ssd1322.h"

// Encoders are decoded in the GPIO interrupt, so OLED frames (about 33 ms at 2 MHz) and SD reads
// in the main loop cannot make it miss steps; the main loop only prints the changes.
typedef struct { const char *name; uint clk, dt; volatile int32_t detents; volatile uint32_t edges, invalid; volatile uint8_t prev; int32_t shown; } enc_t;
typedef struct {
    const char *name; uint pin; bool active_high;
    bool raw, stable; uint64_t changed_ms, pressed_ms; uint32_t presses, bounces;
} key_t;

static enc_t encs[] = {{.name = "TIMER", .clk = 13, .dt = 12}, {.name = "VOLUME", .clk = 15, .dt = 14}};
static key_t keys[] = {
    {.name = "TIMER-ENC", .pin = 19}, {.name = "VOLUME-ENC", .pin = 20},
    {.name = "ALARM", .pin = 21, .active_high = true}, {.name = "MODE", .pin = 22, .active_high = true},
    {.name = "MINUS", .pin = 26, .active_high = true}, {.name = "SETTINGS", .pin = 27, .active_high = true},
    {.name = "TIMER_MODE", .pin = 28, .active_high = true},
};
#define ENC_N (sizeof encs / sizeof encs[0])
#define KEY_N (sizeof keys / sizeof keys[0])
static bool active;
static uint64_t until_ms, started_ms;

static uint8_t enc_state(const enc_t *e) { return (uint8_t)(gpio_get(e->dt) << 1 | gpio_get(e->clk)); }
static bool key_raw(const key_t *k) { return gpio_get(k->pin) == k->active_high; }

static void enc_irq(uint gpio, uint32_t events) {
    (void)events;
    for (unsigned i = 0; i < ENC_N; ++i) {
        enc_t *e = &encs[i];
        if (gpio != e->clk && gpio != e->dt) continue;
        uint8_t cur = enc_state(e);
        if (cur == e->prev) return;
        ++e->edges;
        if ((cur ^ e->prev) == 3) ++e->invalid;      // both lines changed at once: missed step or noise
        // Same rule as G1 controls.c: one step per detent when leaving the resting state 11.
        if (e->prev == 3 && cur == 2) ++e->detents;
        else if (e->prev == 3 && cur == 1) --e->detents;
        e->prev = cur;
        return;
    }
}

void keys_init(void) {
    for (unsigned i = 0; i < ENC_N; ++i) {
        uint pins[2] = {encs[i].clk, encs[i].dt};
        for (int p = 0; p < 2; ++p) { gpio_init(pins[p]); gpio_set_dir(pins[p], GPIO_IN); gpio_pull_up(pins[p]); }
        encs[i].prev = enc_state(&encs[i]);
        for (int p = 0; p < 2; ++p) gpio_set_irq_enabled_with_callback(pins[p], GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, enc_irq);
    }
    for (unsigned i = 0; i < KEY_N; ++i) {
        gpio_init(keys[i].pin); gpio_set_dir(keys[i].pin, GPIO_IN);
        if (keys[i].active_high) gpio_pull_down(keys[i].pin); else gpio_pull_up(keys[i].pin);
    }
}

void keys_start(unsigned seconds) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    for (unsigned i = 0; i < ENC_N; ++i) { encs[i].detents = encs[i].shown = 0; encs[i].edges = encs[i].invalid = 0; encs[i].prev = enc_state(&encs[i]); }
    for (unsigned i = 0; i < KEY_N; ++i) {
        keys[i].raw = keys[i].stable = key_raw(&keys[i]);
        keys[i].changed_ms = now; keys[i].presses = keys[i].bounces = 0;
    }
    printf("[KEYS] watching for %u s. Idle levels:", seconds);
    for (unsigned i = 0; i < KEY_N; ++i) printf(" %s=%s", keys[i].name, keys[i].stable ? "PRESSED" : "up");
    puts("");
    for (unsigned i = 0; i < KEY_N; ++i)
        if (keys[i].stable)
            printf("[KEYS] %s reads pressed while idle: %s\n", keys[i].name, keys[i].active_high ?
                   "TTP223 in toggle mode, OUT inverted (AHLB jumper) or not calibrated yet" : "switch shorted or wired to the wrong pin");
    started_ms = now;
    until_ms = now + (uint64_t)(seconds ? seconds : 60u) * 1000u;
    active = true;
}

void keys_stop(void) {
    if (!active) return;
    active = false;
    puts("[KEYS] summary:");
    for (unsigned i = 0; i < ENC_N; ++i)
        printf("[KEYS]   encoder %-6s detents %+ld, edges %lu, invalid transitions %lu%s\n", encs[i].name, (long)encs[i].detents,
               (unsigned long)encs[i].edges, (unsigned long)encs[i].invalid,
               encs[i].invalid > encs[i].edges / 20u ? "  <- noisy: contact bounce, add 10 nF to GND or check wiring" : "");
    for (unsigned i = 0; i < KEY_N; ++i)
        printf("[KEYS]   %-10s presses %lu, rejected bounces %lu\n", keys[i].name, (unsigned long)keys[i].presses,
               (unsigned long)keys[i].bounces);
}

bool keys_active(void) { return active; }

void keys_service(void) {
    if (!active) return;
    uint64_t now = to_ms_since_boot(get_absolute_time());
    for (unsigned i = 0; i < ENC_N; ++i) {
        enc_t *e = &encs[i];
        int32_t d = e->detents;
        if (d != e->shown) {
            printf("[KEYS] %s %s %ld step(s) (total %+ld)\n", e->name, d > e->shown ? "clockwise" : "counter-clockwise",
                   (long)(d > e->shown ? d - e->shown : e->shown - d), (long)d);
            e->shown = d;
        }
    }
    for (unsigned i = 0; i < KEY_N; ++i) {
        key_t *k = &keys[i];
        bool raw = key_raw(k);
        if (raw != k->raw) {
            if (now - k->changed_ms < 25u) ++k->bounces;
            k->raw = raw; k->changed_ms = now;
        }
        if (raw != k->stable && now - k->changed_ms >= 25u) {   // 25 ms stable, as in G1
            k->stable = raw;
            if (raw) { k->pressed_ms = now; ++k->presses; printf("[KEYS] %s pressed\n", k->name); }
            else printf("[KEYS] %s released after %lu ms%s\n", k->name, (unsigned long)(now - k->pressed_ms),
                        now - k->pressed_ms >= 900u ? " (long press)" : "");
        }
    }
    if (now >= until_ms) keys_stop();
}

void keys_draw(void) {
    char line[48];
    fb_clear(0);
    for (unsigned i = 0; i < ENC_N; ++i) {
        snprintf(line, sizeof line, "%-6s %+5ld  %s", encs[i].name, (long)encs[i].detents, keys[i].stable ? "PUSH" : "");
        fb_text_small(0, (int)(i * 14), line, 15);
    }
    static const char *short_names[] = {"ALM", "MODE", "MIN", "SET", "TMOD"};
    for (unsigned i = 2; i < KEY_N; ++i) {
        int x = (int)(i - 2) * 51;
        if (keys[i].stable) fb_rect(x, 34, 49, 16, 15);
        fb_text_small(x + 4, 36, short_names[i - 2], keys[i].stable ? 0 : 10);
        snprintf(line, sizeof line, "%lu", (unsigned long)keys[i].presses);
        fb_text_small(x + 4, 51, line, 6);
    }
    snprintf(line, sizeof line, "%lus", (unsigned long)((until_ms - to_ms_since_boot(get_absolute_time())) / 1000u));
    fb_text_small(OLED_W - 7 * (int)strlen(line), 0, line, 5);
    ssd1322_flush();
}
