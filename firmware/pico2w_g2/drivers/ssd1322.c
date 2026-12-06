#include "ssd1322.h"
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "oled_font.h"
#include "board.h"

#define OLED_SPI spi1
#define PIN_DC G2_PIN_OLED_DC
#define PIN_CS G2_PIN_OLED_CS
#define PIN_SD_CS G2_PIN_SD_CS

uint8_t oled_fb[OLED_W * OLED_H / 2] __attribute__((aligned(4)));   // word access in frame_sum (0.13.2)

void ssd1322_pins_idle(void) {
    gpio_init(PIN_CS); gpio_set_dir(PIN_CS, GPIO_OUT); gpio_put(PIN_CS, 1);
    gpio_init(PIN_DC); gpio_set_dir(PIN_DC, GPIO_OUT); gpio_put(PIN_DC, 1);
}

static void begin(bool data) {
    gpio_put(PIN_SD_CS, 1);      // never talk to both chips at once
    gpio_put(PIN_DC, data);
    gpio_put(PIN_CS, 0);
}
static void end(void) { gpio_put(PIN_CS, 1); }

static void command(uint8_t cmd, const uint8_t *args, unsigned count) {
    begin(false);
    spi_write_blocking(OLED_SPI, &cmd, 1);
    if (count) {
        gpio_put(PIN_DC, 1);
        spi_write_blocking(OLED_SPI, args, count);
    }
    end();
}
#define CMD(c, ...) do { static const uint8_t a_[] = {__VA_ARGS__}; command((c), a_, sizeof a_); } while (0)
#define CMD0(c) command((c), NULL, 0)

void ssd1322_init(const int8_t *reset_gpios, unsigned reset_count) {
    // Optional hardware reset on prototype pins (harmless when RES# uses the RC network).
    for (unsigned i = 0; i < reset_count; ++i) {
        gpio_init(reset_gpios[i]); gpio_set_dir(reset_gpios[i], GPIO_OUT); gpio_put(reset_gpios[i], 0);
    }
    sleep_ms(10);
    for (unsigned i = 0; i < reset_count; ++i) gpio_put(reset_gpios[i], 1);
    sleep_ms(50);
    // Common init for 256x64 panels (NHD-3.12-25664 / generic "SSD1322 3.12in" modules).
    CMD(0xFD, 0x12);            // unlock
    CMD0(0xAE);                 // display off
    CMD(0xB3, 0x91);            // clock divider / oscillator
    CMD(0xCA, 0x3F);            // multiplex ratio 64
    CMD(0xA2, 0x00);            // display offset
    CMD(0xA1, 0x00);            // start line
    CMD(0xA0, 0x14, 0x11);      // remap: horizontal increment, nibble remap, dual COM
    CMD(0xB5, 0x00);            // GPIO off
    CMD(0xAB, 0x01);            // internal VDD regulator
    CMD(0xB4, 0xA0, 0xFD);      // display enhancement A
    CMD(0xC1, 0x9F);            // contrast
    CMD(0xC7, 0x0F);            // master contrast
    CMD0(0xB9);                 // default linear grey scale
    CMD(0xB1, 0xE2);            // phase length
    CMD(0xD1, 0xA2, 0x20);      // display enhancement B
    CMD(0xBB, 0x1F);            // pre-charge voltage
    CMD(0xB6, 0x08);            // second pre-charge period
    CMD(0xBE, 0x07);            // VCOMH
    CMD0(0xA6);                 // normal display
    CMD0(0xA9);                 // exit partial display
    fb_clear(0);
    ssd1322_invalidate();       // after a (re)start the panel holds nothing known
    ssd1322_flush();
    CMD0(0xAF);                 // display on
}

// Burn-in protection (0.8.4): the picture is sent shifted by whole bytes (2 pixels) sideways and whole
// rows up or down; the frame buffer itself stays where the UI drew it. What is pushed over an edge is
// not shown (the layouts keep their edges empty or nearly so).
static int want_bytes, want_rows;              // requested shift
static int shift_bytes, shift_rows;            // used for the frame on the panel (see edge_free)
void ssd1322_shift(int dx_pixels, int dy_rows) {
    want_bytes = dx_pixels / 2;
    want_rows = dy_rows;
}

// 0.8.5: a shift never pushes drawn pixels over an edge. A direction whose edge columns or rows hold
// anything is not used for this frame (0.8.4 cut the last letter of right-aligned hints and "гПа").
static bool cols_free(int byte) {
    for (int r = 0; r < OLED_H; ++r) if (oled_fb[r * (OLED_W / 2) + byte]) return false;
    return true;
}
static bool row_free(int r) {
    for (int b = 0; b < OLED_W / 2; ++b) if (oled_fb[r * (OLED_W / 2) + b]) return false;
    return true;
}
static void choose_shift(void) {
    shift_bytes = want_bytes;
    shift_rows = want_rows;
    for (int k = 0; k < (shift_bytes < 0 ? -shift_bytes : shift_bytes); ++k)
        if (!cols_free(shift_bytes > 0 ? OLED_W / 2 - 1 - k : k)) { shift_bytes = 0; break; }
    for (int k = 0; k < (shift_rows < 0 ? -shift_rows : shift_rows); ++k)
        if (!row_free(shift_rows > 0 ? OLED_H - 1 - k : k)) { shift_rows = 0; break; }
}

// One physical row: `count` bytes from physical byte `b0`, taken from the shifted frame buffer.
static void send_row(int row, int b0, int count) {
    static uint8_t line[OLED_W / 2];
    int src = row - shift_rows;
    if (!shift_bytes && !shift_rows) { spi_write_blocking(OLED_SPI, &oled_fb[row * (OLED_W / 2) + b0], (size_t)count); return; }
    for (int i = 0; i < count; ++i) {
        int sb = b0 + i - shift_bytes;
        line[i] = src >= 0 && src < OLED_H && sb >= 0 && sb < OLED_W / 2 ? oled_fb[src * (OLED_W / 2) + sb] : 0;
    }
    spi_write_blocking(OLED_SPI, line, (size_t)count);
}

// Unchanged frames are not sent again (0.13.2, audit 9): the panel shares the 2 MHz SPI bus with the
// card, and a whole frame is 8 KB (33 ms). A frame equal to the last one sent (same picture, same
// burn-in shift) is skipped, but a whole frame still goes out at least every 5 s, so the panel heals
// from any disturbed transfer as before.
#define FLUSH_REFRESH_US 5000000ull
static uint32_t last_sum;
static uint64_t last_full_us;
static bool last_valid;
static uint32_t frames_sent, frames_skipped;
static uint32_t frame_sum(void) {
    const uint32_t *w = (const uint32_t *)oled_fb;
    uint32_t h = 2166136261u ^ (uint32_t)(shift_bytes * 131 + shift_rows);
    for (size_t i = 0; i < sizeof oled_fb / 4u; ++i) { h ^= w[i]; h *= 16777619u; }
    return h;
}
void ssd1322_invalidate(void) { last_valid = false; }
void ssd1322_stats(uint32_t *sent, uint32_t *skipped) { *sent = frames_sent; *skipped = frames_skipped; }

void ssd1322_flush(void) {
    choose_shift();                            // the partial colon updates use the same shift
    uint32_t sum = frame_sum();
    uint64_t now = time_us_64();
    if (last_valid && sum == last_sum && now - last_full_us < FLUSH_REFRESH_US) { ++frames_skipped; return; }
    last_sum = sum; last_full_us = now; last_valid = true; ++frames_sent;
    // 256 pixels = 64 column addresses of 4 pixels; these panels start at column 0x1C.
    CMD(0x15, 0x1C, 0x5B);
    CMD(0x75, 0x00, 0x3F);
    begin(false);
    uint8_t write_ram = 0x5C;
    spi_write_blocking(OLED_SPI, &write_ram, 1);
    gpio_put(PIN_DC, 1);
    if (!shift_bytes && !shift_rows) spi_write_blocking(OLED_SPI, oled_fb, sizeof oled_fb);
    else for (int r = 0; r < OLED_H; ++r) send_row(r, 0, OLED_W / 2);
    end();
}

// Part of the frame buffer only (whole 4-pixel columns): used for the clock colon, so the shared SPI
// bus is not loaded with full frames. x, y, w, h are frame-buffer coordinates; the shift is applied.
void ssd1322_flush_rect(int x, int y, int w, int h) {
    x += shift_bytes * 2; y += shift_rows;
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > OLED_W) w = OLED_W - x;
    if (y + h > OLED_H) h = OLED_H - y;
    if (w <= 0 || h <= 0) return;
    int c0 = x / 4, c1 = (x + w - 1) / 4;
    uint8_t cols[2] = {(uint8_t)(0x1C + c0), (uint8_t)(0x1C + c1)}, rows[2] = {(uint8_t)y, (uint8_t)(y + h - 1)};
    command(0x15, cols, 2);
    command(0x75, rows, 2);
    begin(false);
    uint8_t write_ram = 0x5C;
    spi_write_blocking(OLED_SPI, &write_ram, 1);
    gpio_put(PIN_DC, 1);
    for (int r = y; r < y + h; ++r) send_row(r, c0 * 2, (c1 - c0 + 1) * 2);
    end();
}

void ssd1322_contrast(uint8_t value) { command(0xC1, &value, 1); }
void ssd1322_display(bool on) { CMD0(on ? 0xAF : 0xAE); }
void ssd1322_invert(bool on) { CMD0(on ? 0xA7 : 0xA6); }
void ssd1322_all_on(bool on) { CMD0(on ? 0xA5 : 0xA6); }
void ssd1322_raw(uint8_t cmd, const uint8_t *args, unsigned count) { command(cmd, args, count); }

void ssd1322_flip(bool on) {
    // Normal: horizontal increment, nibble remap, COM scan up, dual COM (0x14 0x11).
    // 180 degrees: column address remap instead of nibble remap, COM scan down (0x06 0x11).
    uint8_t args[2] = {(uint8_t)(on ? 0x06 : 0x14), 0x11};
    command(0xA0, args, 2);
}

void fb_clear(uint8_t grey) {
    grey &= 15u;
    memset(oled_fb, (grey << 4) | grey, sizeof oled_fb);
}

void fb_pixel(int x, int y, uint8_t grey) {
    if (x < 0 || y < 0 || x >= OLED_W || y >= OLED_H) return;
    uint8_t *p = &oled_fb[y * (OLED_W / 2) + x / 2];
    grey &= 15u;
    if (x & 1) *p = (uint8_t)((*p & 0xF0u) | grey);
    else *p = (uint8_t)((*p & 0x0Fu) | (grey << 4));
}

void fb_rect(int x, int y, int w, int h, uint8_t grey) {
    for (int j = y; j < y + h; ++j)
        for (int i = x; i < x + w; ++i) fb_pixel(i, j, grey);
}

static int draw_glyph(int x, int y, const uint8_t *px, int w, int h, uint8_t max_grey) {
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            uint8_t v = px[j * w + i];
            if (v) fb_pixel(x + i, y + j, (uint8_t)((v * max_grey + 7) / 15));
        }
    return x + w;
}

// UTF-8 decoding: one code point per call; malformed bytes become U+FFFD (drawn as '?').
uint32_t utf8_next(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;
    int extra = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (extra < 0) { *s = (const char *)p; return 0xFFFD; }
    c &= extra == 0 ? 0x7F : extra == 1 ? 0x1F : extra == 2 ? 0x0F : 0x07;
    for (int i = 0; i < extra; ++i) {
        if ((*p & 0xC0) != 0x80) { *s = (const char *)p; return 0xFFFD; }
        c = (c << 6) | (*p++ & 0x3F);
    }
    *s = (const char *)p;
    return c;
}

// Two font styles (G2 0.4.2): smooth = anti-aliased DejaVu, pixel = Terminus without
// anti-aliasing (crisp like a monochrome OLED). Same characters and line height (13) in both.
static bool pixel_font = true;
void fb_font_pixel(bool on) { pixel_font = on; }
bool fb_font_is_pixel(void) { return pixel_font; }

static int small_index(uint32_t cp) {
    int lo = 0, hi = FONT_SMALL_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (font_small_cp[mid] == cp) return mid;
        if (font_small_cp[mid] < cp) lo = mid + 1; else hi = mid - 1;
    }
    return cp == '?' ? 0 : small_index('?');
}

int fb_small_w(void) { return pixel_font ? FONT_SMALL_PIX_W : FONT_SMALL_W; }

int fb_text_small(int x, int y, const char *text, uint8_t max_grey) {
    while (*text) {
        int i = small_index(utf8_next(&text));
        x = pixel_font ? draw_glyph(x, y, font_small_pix_px[i], FONT_SMALL_PIX_W, FONT_SMALL_PIX_H, max_grey)
                       : draw_glyph(x, y, font_small_px[i], FONT_SMALL_W, FONT_SMALL_H, max_grey);
    }
    return x;
}

int fb_text_width_small(const char *text) {
    int n = 0;
    while (*text) { utf8_next(&text); ++n; }
    return n * fb_small_w();
}

// Clock faces for the large layout (0.4.5): 1 seven-segment, 2 pixel, 3 smooth; 28x46 digits.
static const uint8_t (*clock_face_px(int face))[CLOCK_SEG_W * CLOCK_SEG_H] {
    return face == 1 ? clock_seg_px : face == 3 ? clock_smooth_px : clock_pix_px;
}
// ';' = a colon that is switched off (blinking): same advance, nothing drawn.
int fb_clock_advance(char c) { return c == ':' || c == ';' ? CLOCK_FACE_COLON_W + 3 : CLOCK_SEG_W + 3; }
int fb_clock_width(const char *text) {
    int w = 0;
    for (; *text; ++text) w += fb_clock_advance(*text);
    return w;
}
int fb_text_clock(int face, int x, int y, const char *text, uint8_t max_grey) {
    for (; *text; ++text) {
        const char *hit = strchr(clock_seg_chars, *text);
        if (hit && *text) draw_glyph(x, y, clock_face_px(face)[hit - clock_seg_chars], CLOCK_SEG_W, CLOCK_SEG_H, max_grey);
        x += fb_clock_advance(*text);
    }
    return x;
}

// ---- Clock time "HH:MM" with a centred, fading colon (0.4.8) ---------------------------------
// style 0: the big font of the classic layout (current font style); 1-3: the clock faces.
// Digits keep fixed places; the colon is centred in the gap between the ink of its neighbours
// (a narrow '1' no longer pushes it off centre) and drawn with its own grey level.
typedef struct { const uint8_t *px; int w, h; } glyph_t;
static glyph_t time_glyph(int style, char c) {
    if (style) {
        const char *hit = strchr(clock_seg_chars, c);
        return hit && c ? (glyph_t){clock_face_px(style)[hit - clock_seg_chars], CLOCK_SEG_W, CLOCK_SEG_H} : (glyph_t){0};
    }
    const char *chars = pixel_font ? font_big_pix_chars : font_big_chars;
    const char *hit = strchr(chars, c);
    if (!hit || !c) return (glyph_t){0};
    return pixel_font ? (glyph_t){font_big_pix_px[hit - chars], FONT_BIG_PIX_W, FONT_BIG_PIX_H}
                      : (glyph_t){font_big_px[hit - chars], FONT_BIG_W, FONT_BIG_H};
}
static void ink(glyph_t g, int *l, int *r) {
    *l = g.w; *r = -1;
    for (int c = 0; c < g.w; ++c)
        for (int y = 0; y < g.h; ++y)
            if (g.px[y * g.w + c]) { if (c < *l) *l = c; if (c > *r) *r = c; break; }
    if (*r < 0) { *l = 0; *r = g.w - 1; }
}
static int time_advance(int style, char c) {
    bool colon = c == ':' || c == ';';
    if (style) return colon ? CLOCK_FACE_COLON_W + 3 : CLOCK_SEG_W + 3;
    return colon ? fb_big_colon_w() : fb_big_digit_w();
}
static struct { bool valid; int style, x, y, bx, bw, bh; } colon_last;

int fb_time(int style, int x, int y, const char *t, uint8_t grey, uint8_t colon_grey) {
    int xs[8], n = 0;
    for (const char *p = t; *p && n < 8; ++p) { xs[n++] = x; x += time_advance(style, *p); }
    colon_last.valid = false;
    for (int i = 0; i < n; ++i) {
        char c = t[i];
        if (c == ':' || c == ';') continue;
        glyph_t g = time_glyph(style, c);
        if (g.px) draw_glyph(xs[i], y, g.px, g.w, g.h, grey);
    }
    for (int i = 1; i + 1 < n; ++i) {
        if (t[i] != ':' && t[i] != ';') continue;
        glyph_t a = time_glyph(style, t[i - 1]), b = time_glyph(style, t[i + 1]), k = time_glyph(style, ':');
        if (!a.px || !b.px || !k.px) continue;
        int al, ar, bl, br, kl, kr;
        ink(a, &al, &ar); ink(b, &bl, &br); ink(k, &kl, &kr);
        int right = xs[i - 1] + ar, left = xs[i + 1] + bl;          // the gap is right+1 .. left-1
        int cx = (right + 1 + left) / 2 - (kl + kr + 1) / 2;
        colon_last.valid = true; colon_last.style = style; colon_last.x = cx; colon_last.y = y;
        colon_last.bx = right + 1; colon_last.bw = left - right - 1; colon_last.bh = k.h;
        if (t[i] == ':' && colon_grey) draw_glyph(cx, y, k.px, k.w, k.h, colon_grey);
    }
    return x;
}

bool fb_time_colon_refresh(uint8_t colon_grey) {
    if (!colon_last.valid) return false;
    glyph_t k = time_glyph(colon_last.style, ':');
    fb_rect(colon_last.bx, colon_last.y, colon_last.bw, colon_last.bh, 0);
    if (colon_grey) draw_glyph(colon_last.x, colon_last.y, k.px, k.w, k.h, colon_grey);
    ssd1322_flush_rect(colon_last.bx, colon_last.y, colon_last.bw, colon_last.bh);
    return true;
}
void fb_time_forget(void) { colon_last.valid = false; }

// Medium digits (seconds beside the big time).
int fb_mid_w(void) { return pixel_font ? FONT_MID_PIX_W : FONT_MID_W; }
int fb_mid_bottom(void) { return pixel_font ? 18 : 20; }       // lowest row of the digits in the cell
int fb_text_mid(int x, int y, const char *text, uint8_t max_grey) {
    const char *chars = pixel_font ? font_mid_pix_chars : font_mid_chars;
    for (; *text; ++text) {
        const char *hit = strchr(chars, *text);
        if (hit && *text) {
            if (pixel_font) draw_glyph(x, y, font_mid_pix_px[hit - chars], FONT_MID_PIX_W, FONT_MID_PIX_H, max_grey);
            else draw_glyph(x, y, font_mid_px[hit - chars], FONT_MID_W, FONT_MID_H, max_grey);
        }
        x += fb_mid_w();
    }
    return x;
}

// Big digits: a narrower advance for ':' keeps HH:MM:SS within 256 pixels.
int fb_big_digit_w(void) { return pixel_font ? FONT_BIG_PIX_W : FONT_BIG_W; }
int fb_big_colon_w(void) { return pixel_font ? 8 : 15; }
int fb_big_bottom(void) { return pixel_font ? 26 : 31; }      // lowest row of the digits in the cell

int fb_text_width_big(const char *text) {
    int w = 0;
    for (; *text; ++text) w += *text == ':' || *text == ';' ? fb_big_colon_w() : fb_big_digit_w();
    return w;
}

int fb_text_big(int x, int y, const char *text) {
    const char *chars = pixel_font ? font_big_pix_chars : font_big_chars;
    for (; *text; ++text) {
        const char *hit = strchr(chars, *text);
        bool colon = *text == ':' || *text == ';';     // ';' = colon switched off (blinking)
        if (hit && *text) {
            int shift = colon ? (pixel_font ? -4 : -5) : 0;
            if (pixel_font) draw_glyph(x + shift, y, font_big_pix_px[hit - chars], FONT_BIG_PIX_W, FONT_BIG_PIX_H, 15);
            else draw_glyph(x + shift, y, font_big_px[hit - chars], FONT_BIG_W, FONT_BIG_H, 15);
        }
        x += colon ? fb_big_colon_w() : fb_big_digit_w();
    }
    return x;
}
