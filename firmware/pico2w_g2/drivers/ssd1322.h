#pragma once
#include <stdbool.h>
#include <stdint.h>

// SSD1322 256x64 OLED, 4-wire SPI on the bus shared with the SD card (SPI1).
// G2 pins: CLK GP10, DIN GP11, D/C GP3, CS GP7. RES# uses an RC reset; the test
// additionally pulses the optional reset GPIOs given to ssd1322_init().
#define OLED_W 256
#define OLED_H 64

extern uint8_t oled_fb[OLED_W * OLED_H / 2]; // two pixels per byte, high nibble = left pixel

void ssd1322_pins_idle(void);                 // CS high before any SPI user starts
void ssd1322_init(const int8_t *reset_gpios, unsigned reset_count);
void ssd1322_flush(void);                     // whole frame buffer to display RAM
// Burn-in protection (0.8.4): send the picture shifted (dx in pixels, rounded to 2; dy in rows).
void ssd1322_shift(int dx_pixels, int dy_rows);
void ssd1322_invalidate(void);                 // next flush sends the whole frame (0.13.2)
void ssd1322_stats(uint32_t *sent, uint32_t *skipped);   // whole frames sent / skipped as unchanged
void ssd1322_contrast(uint8_t value);         // 0..255 (command 0xC1)
void ssd1322_display(bool on);
void ssd1322_invert(bool on);
void ssd1322_all_on(bool on);
// Rotate the picture by 180 degrees (remap register 0xA0); takes effect with the next flush.
void ssd1322_flip(bool on);
// Raw command with up to 4 parameter bytes (diagnosis, for example A0 06 11).
void ssd1322_raw(uint8_t cmd, const uint8_t *args, unsigned count);                 // 0xA5 / 0xA6: every pixel at full grey, ignores RAM

void fb_clear(uint8_t grey);
void fb_pixel(int x, int y, uint8_t grey);
void fb_rect(int x, int y, int w, int h, uint8_t grey);
int fb_text_small(int x, int y, const char *text, uint8_t max_grey);   // UTF-8; returns end x
int fb_text_width_small(const char *text);                              // pixels (6 or 7 per code point)
int fb_small_w(void);                                                   // advance of the small font
void fb_font_pixel(bool on);                                            // true: crisp pixel font (default)
bool fb_font_is_pixel(void);
int fb_big_digit_w(void);
int fb_big_colon_w(void);
int fb_big_bottom(void);                                                // lowest digit row in the big cell
int fb_text_width_big(const char *text);
int fb_text_mid(int x, int y, const char *text, uint8_t max_grey);    // digits only, 12x24 / 15x24
// Large clock digits (28x46): face 1 seven-segment, 2 pixel, 3 smooth; '0'-'9' and ':'.
int fb_text_clock(int face, int x, int y, const char *text, uint8_t max_grey);
int fb_clock_width(const char *text);
// "HH:MM" on the classic big font (style 0) or a clock face (1-3) with the colon centred between its
// neighbours' ink and drawn with colon_grey (0 = off); fb_time_colon_refresh() redraws only the colon.
int fb_time(int style, int x, int y, const char *hhmm, uint8_t grey, uint8_t colon_grey);
bool fb_time_colon_refresh(uint8_t colon_grey);
void fb_time_forget(void);
void ssd1322_flush_rect(int x, int y, int w, int h);
int fb_mid_w(void);
int fb_mid_bottom(void);
uint32_t utf8_next(const char **text);                                  // next code point, advances
int fb_text_big(int x, int y, const char *text);
