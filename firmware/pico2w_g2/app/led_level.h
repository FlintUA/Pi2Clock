#pragma once
#include <stdint.h>

// LED brightness levels (0.14.0, user 2026-12-12: the LEDs were far too bright even at 10 %; a range from
// barely visible in a dark room to a bright room). Level 0 is off, 1..20 step about 1.3x each on the
// WS2812's 0..255 scale, so the low end is fine-grained where the eye is most sensitive.
#define LED_LEVELS 20u
static const uint8_t led_level_value[LED_LEVELS + 1u] = {
    0, 1, 2, 3, 4, 5, 7, 9, 12, 16, 21, 28, 37, 48, 62, 80, 103, 133, 170, 210, 255};

// The level nearest to an old percent setting (before 0.14.0: 0..100 % of 255).
static inline uint8_t led_level_from_percent(unsigned percent) {
    unsigned want = (percent > 100u ? 100u : percent) * 255u / 100u, best = 0;
    for (unsigned l = 1; l <= LED_LEVELS; ++l) {
        unsigned d = led_level_value[l] > want ? led_level_value[l] - want : want - led_level_value[l];
        unsigned bd = led_level_value[best] > want ? led_level_value[best] - want : want - led_level_value[best];
        if (d < bd) best = l;
    }
    return (uint8_t)best;
}
