#pragma once
#include <stdbool.h>
#include <stdint.h>

// Encoders (decoded in the GPIO interrupt, G1 detent rule) and the seven keys, as events.
// Touch keys come from an MCP23017 at 0x20 (Full variant, INTA on GP21) if one answers,
// otherwise directly from GPIO (Base variant). Touch polarity: auto (all idle HIGH at start
// means active-low modules), normal (touch = HIGH) or inverted (touch = LOW).
typedef enum {
    KEY_TIMER_ENC, KEY_VOLUME_ENC, KEY_ALARM, KEY_MODE, KEY_MINUS, KEY_SETTINGS, KEY_TIMER_MODE, KEY_COUNT
} input_key_t;

typedef enum { INPUT_NONE, INPUT_TURN, INPUT_PRESS, INPUT_RELEASE } input_type_t;

typedef struct {
    input_type_t type;
    input_key_t key;        // TURN: KEY_TIMER_ENC or KEY_VOLUME_ENC
    int8_t steps;           // TURN: signed detents since the last event
    uint32_t held_ms;       // RELEASE: press duration
} input_event_t;

typedef enum { TOUCH_AUTO = 0, TOUCH_NORMAL = 1, TOUCH_INVERTED = 2 } touch_polarity_t;

void inputs_init(touch_polarity_t polarity);
bool inputs_poll(input_event_t *event);      // true while events are pending; call every loop pass
bool inputs_mcp_present(void);
bool inputs_touch_inverted(void);
void inputs_set_polarity(touch_polarity_t polarity);
const char *inputs_key_name(input_key_t key);
#define INPUT_LONG_PRESS_MS 900u
