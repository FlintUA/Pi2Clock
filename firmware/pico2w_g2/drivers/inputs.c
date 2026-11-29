#include "inputs.h"
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "board.h"

#define MCP_ADDR 0x20
#define DEBOUNCE_MS 25u

typedef struct { uint clk, dt; volatile int32_t detents; volatile uint8_t state; int32_t reported; } enc_t;
static enc_t encs[2] = {{.clk = G2_PIN_ENC_TIMER_CLK, .dt = G2_PIN_ENC_TIMER_DT},
                        {.clk = G2_PIN_ENC_VOL_CLK, .dt = G2_PIN_ENC_VOL_DT}};

typedef struct { uint pin; int8_t mcp_bit; bool touch; bool raw, stable; uint64_t changed_ms, pressed_ms; } key_state_t;
static key_state_t keys[KEY_COUNT] = {
    [KEY_TIMER_ENC] = {.pin = G2_PIN_ENC_TIMER_SW, .mcp_bit = -1},
    [KEY_VOLUME_ENC] = {.pin = G2_PIN_ENC_VOL_SW, .mcp_bit = -1},
    [KEY_ALARM] = {.pin = G2_PIN_KEY_ALARM, .mcp_bit = 0, .touch = true},
    [KEY_MODE] = {.pin = G2_PIN_KEY_MODE, .mcp_bit = 1, .touch = true},
    [KEY_MINUS] = {.pin = G2_PIN_KEY_MINUS, .mcp_bit = 2, .touch = true},
    [KEY_SETTINGS] = {.pin = G2_PIN_KEY_SETTINGS, .mcp_bit = 3, .touch = true},
    [KEY_TIMER_MODE] = {.pin = G2_PIN_KEY_TIMER_MODE, .mcp_bit = 4, .touch = true},
};
static const char *const names[KEY_COUNT] = {"TIMER-ENC", "VOLUME-ENC", "ALARM", "MODE", "MINUS", "SETTINGS", "TIMER_MODE"};

static bool mcp_present, inverted;
static uint8_t mcp_gpioa;
static volatile bool mcp_irq;
static uint64_t mcp_last_ms;
static unsigned enc_next;   // round-robin so both encoders report

static uint8_t enc_pins(const enc_t *e) { return (uint8_t)(gpio_get(e->dt) << 1 | gpio_get(e->clk)); }

// Full-step quadrature state machine (after Ben Buxton's rotary decoder): a step counts only
// after the complete sequence back to the resting state 11, so contact bounce and a slight
// turn back after a detent are ignored. Version 0.1.0 counted on the first edge leaving 11
// (the G1 rule), which made the TIMER encoder react to a light touch backwards and let the
// VOLUME encoder skip or jump.
enum { R_START, R_A_FINAL, R_A_BEGIN, R_A_NEXT, R_B_BEGIN, R_B_FINAL, R_B_NEXT, STEP_A = 0x10, STEP_B = 0x20 };
static const uint8_t steps_table[7][4] = {
    [R_START]   = {R_START,   R_A_BEGIN, R_B_BEGIN, R_START},
    [R_A_FINAL] = {R_A_NEXT,  R_START,   R_A_FINAL, R_START | STEP_A},
    [R_A_BEGIN] = {R_A_NEXT,  R_A_BEGIN, R_START,   R_START},
    [R_A_NEXT]  = {R_A_NEXT,  R_A_BEGIN, R_A_FINAL, R_START},
    [R_B_BEGIN] = {R_B_NEXT,  R_START,   R_B_BEGIN, R_START},
    [R_B_FINAL] = {R_B_NEXT,  R_B_FINAL, R_START,   R_START | STEP_B},
    [R_B_NEXT]  = {R_B_NEXT,  R_B_FINAL, R_B_BEGIN, R_START},
};

static void gpio_irq(uint gpio, uint32_t events) {
    (void)events;
    if (gpio == G2_PIN_MCP_INTA) { mcp_irq = true; return; }
    for (unsigned i = 0; i < 2; ++i) {
        enc_t *e = &encs[i];
        if (gpio != e->clk && gpio != e->dt) continue;
        uint8_t next = steps_table[e->state & 0x0F][enc_pins(e)];
        e->state = next;
        // Direction as in G1: 11 -> 10 (DT high, CLK low) first is clockwise (+1).
        if (next & STEP_B) ++e->detents;
        else if (next & STEP_A) --e->detents;
        return;
    }
}

static bool mcp_write(uint8_t reg, uint8_t v) {
    uint8_t b[2] = {reg, v};
    return i2c_write_timeout_us(i2c0, MCP_ADDR, b, 2, false, 5000) == 2;
}
static bool mcp_read(uint8_t reg, uint8_t *v) {
    return i2c_write_timeout_us(i2c0, MCP_ADDR, &reg, 1, true, 5000) == 1 &&
           i2c_read_timeout_us(i2c0, MCP_ADDR, v, 1, false, 5000) == 1;
}

static bool touch_level(const key_state_t *k) {
    return k->mcp_bit >= 0 && mcp_present ? (mcp_gpioa >> k->mcp_bit) & 1u : gpio_get(k->pin);
}
static bool key_raw(const key_state_t *k) {
    if (!k->touch) return !gpio_get(k->pin);                // encoder switches: active low
    return touch_level(k) != inverted;
}

void inputs_set_polarity(touch_polarity_t polarity) {
    if (polarity == TOUCH_AUTO) {
        unsigned high = 0;
        for (unsigned i = 0; i < KEY_COUNT; ++i) if (keys[i].touch && touch_level(&keys[i])) ++high;
        inverted = high == 5;          // all five HIGH while nobody touches: active-low modules
    } else inverted = polarity == TOUCH_INVERTED;
    uint64_t now = to_ms_since_boot(get_absolute_time());
    for (unsigned i = 0; i < KEY_COUNT; ++i) { keys[i].raw = keys[i].stable = key_raw(&keys[i]); keys[i].changed_ms = now; }
    printf("[INPUT] touch polarity %s%s\n", inverted ? "inverted (touch = LOW)" : "normal (touch = HIGH)",
           polarity == TOUCH_AUTO ? " (auto)" : "");
}

void inputs_init(touch_polarity_t polarity) {
    for (unsigned i = 0; i < 2; ++i) {
        uint pins[2] = {encs[i].clk, encs[i].dt};
        for (int p = 0; p < 2; ++p) {
            gpio_init(pins[p]); gpio_set_dir(pins[p], GPIO_IN); gpio_pull_up(pins[p]);
            gpio_set_irq_enabled_with_callback(pins[p], GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, gpio_irq);
        }
        encs[i].state = R_START;
    }
    uint8_t iocon;
    mcp_present = mcp_read(0x0A, &iocon) &&
        mcp_write(0x0A, 0x04) &&                          // INT open-drain, active low
        mcp_write(0x00, 0xFF) && mcp_write(0x01, 0xFF) && // all inputs
        mcp_write(0x0C, 0xE0) && mcp_write(0x0D, 0xFF) && // pull-ups only on unused pins
        mcp_write(0x02, 0x00) && mcp_write(0x08, 0x00) && // no inversion, interrupt on change
        mcp_write(0x04, 0x1F) && mcp_read(0x12, &mcp_gpioa);
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        if (keys[i].touch && mcp_present) continue;
        gpio_init(keys[i].pin); gpio_set_dir(keys[i].pin, GPIO_IN);
        if (keys[i].touch) gpio_pull_down(keys[i].pin); else gpio_pull_up(keys[i].pin);
    }
    if (mcp_present) {
        gpio_init(G2_PIN_MCP_INTA); gpio_set_dir(G2_PIN_MCP_INTA, GPIO_IN); gpio_pull_up(G2_PIN_MCP_INTA);
        gpio_set_irq_enabled_with_callback(G2_PIN_MCP_INTA, GPIO_IRQ_EDGE_FALL, true, gpio_irq);
    }
    printf("[INPUT] touch keys %s\n", mcp_present ? "on MCP23017 0x20 (GPA0-4, INTA GP21)" : "on GPIO 21/22/26/27/28");
    sleep_ms(50);   // TTP223 settle before the polarity check
    if (mcp_present) mcp_read(0x12, &mcp_gpioa);
    inputs_set_polarity(polarity);
}

bool inputs_poll(input_event_t *ev) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    if (mcp_present && (mcp_irq || !gpio_get(G2_PIN_MCP_INTA) || now - mcp_last_ms >= 20u)) {
        mcp_irq = false;
        uint8_t v;
        if (mcp_read(0x12, &v)) mcp_gpioa = v;               // reading GPIOA releases INTA
        mcp_last_ms = now;
    }
    for (unsigned n = 0; n < 2; ++n) {
        unsigned i = (enc_next + n) % 2u;
        enc_t *e = &encs[i];
        int32_t d = e->detents;
        if (d != e->reported) {
            int32_t steps = d - e->reported;
            if (steps > 127) steps = 127;
            if (steps < -127) steps = -127;
            e->reported += steps;
            enc_next = i + 1u;
            *ev = (input_event_t){.type = INPUT_TURN, .key = i ? KEY_VOLUME_ENC : KEY_TIMER_ENC, .steps = (int8_t)steps};
            return true;
        }
    }
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        key_state_t *k = &keys[i];
        bool raw = key_raw(k);
        if (raw != k->raw) { k->raw = raw; k->changed_ms = now; }
        if (raw == k->stable || now - k->changed_ms < DEBOUNCE_MS) continue;
        k->stable = raw;
        if (raw) { k->pressed_ms = now; *ev = (input_event_t){.type = INPUT_PRESS, .key = (input_key_t)i}; }
        else *ev = (input_event_t){.type = INPUT_RELEASE, .key = (input_key_t)i, .held_ms = (uint32_t)(now - k->pressed_ms)};
        return true;
    }
    return false;
}

bool inputs_mcp_present(void) { return mcp_present; }
bool inputs_touch_inverted(void) { return inverted; }
const char *inputs_key_name(input_key_t key) { return (unsigned)key < KEY_COUNT ? names[key] : "?"; }
