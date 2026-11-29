#include "keys.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "ssd1322.h"
#include "hardware/i2c.h"

// Encoders are decoded in the GPIO interrupt, so OLED frames (about 33 ms at 2 MHz) and SD reads
// in the main loop cannot make it miss steps; the main loop only prints the changes.
typedef struct { const char *name; uint clk, dt; volatile int32_t detents; volatile uint32_t edges, invalid; volatile uint8_t prev; int32_t shown; } enc_t;
typedef struct {
    const char *name; uint pin; bool active_high; int8_t mcp_bit;   // mcp_bit >= 0: read via MCP23017 GPA
    bool raw, stable; uint64_t changed_ms, pressed_ms; uint32_t presses, bounces;
} key_t;

static enc_t encs[] = {{.name = "TIMER", .clk = 13, .dt = 12}, {.name = "VOLUME", .clk = 15, .dt = 14}};
static key_t keys[] = {
    {.name = "TIMER-ENC", .pin = 19, .mcp_bit = -1}, {.name = "VOLUME-ENC", .pin = 20, .mcp_bit = -1},   // direct GPIO, never MCP
    {.name = "ALARM", .pin = 21, .active_high = true, .mcp_bit = -1}, {.name = "MODE", .pin = 22, .active_high = true, .mcp_bit = -1},
    {.name = "MINUS", .pin = 26, .active_high = true, .mcp_bit = -1}, {.name = "SETTINGS", .pin = 27, .active_high = true, .mcp_bit = -1},
    {.name = "TIMER_MODE", .pin = 28, .active_high = true, .mcp_bit = -1},
};
#define ENC_N (sizeof encs / sizeof encs[0])
#define KEY_N (sizeof keys / sizeof keys[0])
static bool active;
static uint32_t overlaps;
static uint64_t until_ms, started_ms;

static uint8_t enc_state(const enc_t *e) { return (uint8_t)(gpio_get(e->dt) << 1 | gpio_get(e->clk)); }
// Full variant (HARDWARE.md section 7): the five TTP223 on MCP23017 GPA0-GPA4 at 0x20,
// INTA open-drain on GP21 with pull-up. Base variant: keys directly on GP21/22/26/27/28.
#define MCP_ADDR 0x20
#define PIN_MCP_INTA 21
static bool mcp_present;
static uint8_t mcp_gpioa;
static volatile bool mcp_int_flag;
static uint32_t mcp_interrupts, mcp_reads, mcp_errors, mcp_changes;
static bool mcp_inverted;   // TTP223 modules that idle HIGH (jumper A closed or such a batch)
static uint64_t mcp_last_read_ms;

static bool mcp_write(uint8_t reg, uint8_t v) {
    uint8_t b[2] = {reg, v};
    return i2c_write_timeout_us(i2c0, MCP_ADDR, b, 2, false, 5000) == 2;
}
static bool mcp_read(uint8_t reg, uint8_t *v) {
    return i2c_write_timeout_us(i2c0, MCP_ADDR, &reg, 1, true, 5000) == 1 &&
           i2c_read_timeout_us(i2c0, MCP_ADDR, v, 1, false, 5000) == 1;
}
static bool mcp_init(void) {
    uint8_t iocon;
    if (!mcp_read(0x0A, &iocon)) return false;                  // IOCON (BANK = 0 after reset)
    bool ok = mcp_write(0x0A, 0x04) &&                          // ODR: INT open-drain, active low
              mcp_write(0x00, 0xFF) && mcp_write(0x01, 0xFF) && // IODIRA/B: all inputs
              mcp_write(0x0C, 0xE0) &&                          // GPPUA: pull-ups only on unused GPA5-7
              mcp_write(0x0D, 0xFF) &&                          // GPPUB: unused port B pulled up
              mcp_write(0x02, 0x00) &&                          // IPOLA: no inversion
              mcp_write(0x08, 0x00) &&                          // INTCONA: interrupt on any change
              mcp_write(0x04, 0x1F);                            // GPINTENA: GPA0-GPA4
    ok = ok && mcp_read(0x12, &mcp_gpioa);                      // GPIOA read also clears INTA
    return ok;
}
static bool key_raw(const key_t *k) {
    if (k->mcp_bit >= 0) return ((mcp_gpioa >> k->mcp_bit) & 1u) != mcp_inverted;
    return gpio_get(k->pin) == k->active_high;
}
static void mcp_service(uint64_t now) {
    if (!mcp_present) return;
    bool due = mcp_int_flag || !gpio_get(PIN_MCP_INTA) || now - mcp_last_read_ms >= 20u;   // 20 ms polling fallback
    if (!due) return;
    if (mcp_int_flag) { mcp_int_flag = false; ++mcp_interrupts; }
    uint8_t v;
    if (mcp_read(0x12, &v)) { if ((v ^ mcp_gpioa) & 0x1F) ++mcp_changes; mcp_gpioa = v; ++mcp_reads; } else ++mcp_errors;
    mcp_last_read_ms = now;
}

static void enc_irq(uint gpio, uint32_t events) {
    (void)events;
    if (gpio == PIN_MCP_INTA) { if (mcp_present) mcp_int_flag = true; return; }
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
    mcp_present = mcp_init();
    if (mcp_present) {
        for (unsigned i = 2; i < KEY_N; ++i) keys[i].mcp_bit = (int8_t)(i - 2);   // GPA0..GPA4
        gpio_init(PIN_MCP_INTA); gpio_set_dir(PIN_MCP_INTA, GPIO_IN); gpio_pull_up(PIN_MCP_INTA);
        gpio_set_irq_enabled_with_callback(PIN_MCP_INTA, GPIO_IRQ_EDGE_FALL, true, enc_irq);
        printf("[KEYS] MCP23017 at 0x20: touch keys on GPA0-GPA4, INTA on GP21 (Full variant); GPIOA=0x%02X\n", mcp_gpioa);
    } else puts("[KEYS] no MCP23017: touch keys read directly on GP21/22/26/27/28 (Base variant)");
    for (unsigned i = 0; i < KEY_N; ++i) {
        if (keys[i].mcp_bit >= 0) continue;
        gpio_init(keys[i].pin); gpio_set_dir(keys[i].pin, GPIO_IN);
        if (keys[i].active_high) gpio_pull_down(keys[i].pin); else gpio_pull_up(keys[i].pin);
    }
}

void keys_start(unsigned seconds) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    if (mcp_present) {
        mcp_service(now + 1000u);
        mcp_interrupts = mcp_reads = mcp_errors = mcp_changes = 0;
        printf("[KEYS] MCP23017 GPIOA=0x%02X (GPA0-4 = ALARM MODE MINUS SETTINGS TIMER_MODE), touch polarity %s\n",
               mcp_gpioa, mcp_inverted ? "inverted (touch = LOW)" : "normal (touch = HIGH)");
        if (!mcp_inverted && (mcp_gpioa & 0x1F) == 0x1F)
            puts("[KEYS] all five touch inputs are HIGH without touching: the TTP223 modules are in active-low mode "
                 "(jumper A closed or such a batch). Use 'keys-invert on' or open jumper A on each module.");
    }
    for (unsigned i = 0; i < ENC_N; ++i) { encs[i].detents = encs[i].shown = 0; encs[i].edges = encs[i].invalid = 0; encs[i].prev = enc_state(&encs[i]); }
    for (unsigned i = 0; i < KEY_N; ++i) {
        keys[i].raw = keys[i].stable = key_raw(&keys[i]);
        keys[i].changed_ms = now; keys[i].presses = keys[i].bounces = 0;
    }
    overlaps = 0;
    printf("[KEYS] watching for %u s. Idle levels:", seconds);
    for (unsigned i = 0; i < KEY_N; ++i) printf(" %s=%s", keys[i].name, keys[i].stable ? "PRESSED" : "up");
    puts("");
    for (unsigned i = 0; i < KEY_N; ++i)
        if (keys[i].stable)
            printf("[KEYS] %s reads pressed while idle: %s\n", keys[i].name, keys[i].active_high ?
                   "TTP223 in toggle mode, OUT inverted (jumper A) or not calibrated yet; with MCP23017: missing pull-down on that GPA pin"
                   : "switch shorted or wired to the wrong pin");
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
    printf("[KEYS]   touch keys pressed while another was held: %lu%s\n", (unsigned long)overlaps,
           overlaps ? "  <- cross-talk between neighbouring sensors (spacing, ground between pads, sensitivity)" : "");
    if (mcp_present)
        printf("[KEYS]   MCP23017: %lu GPIOA changes, %lu INTA interrupts, %lu reads, %lu I2C errors%s\n",
               (unsigned long)mcp_changes, (unsigned long)mcp_interrupts, (unsigned long)mcp_reads, (unsigned long)mcp_errors,
               mcp_changes && !mcp_interrupts ? "  <- inputs changed but INTA never fired: check INTA (pin 20) -> GP21" :
               !mcp_changes ? "  <- the touch inputs never changed" : "");
}

bool keys_active(void) { return active; }
void keys_invert(bool on) { mcp_inverted = on; printf("[KEYS] touch polarity %s\n", on ? "inverted (touch = LOW)" : "normal (touch = HIGH)"); }

void keys_service(void) {
    if (!active) return;
    uint64_t now = to_ms_since_boot(get_absolute_time());
    mcp_service(now);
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
            if (raw) {
                k->pressed_ms = now; ++k->presses;
                // Touch keys only: another key already held = possible cross-talk between neighbours.
                const char *other = NULL;
                for (unsigned j = 2; j < KEY_N && i >= 2; ++j) if (j != i && keys[j].stable) other = keys[j].name;
                if (other) ++overlaps;
                printf("[KEYS] %s pressed%s%s\n", k->name, other ? "  <- while held: " : "", other ? other : "");
            }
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
