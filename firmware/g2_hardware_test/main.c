// Pi2Clock G2 hardware test: SSD1322 OLED + SPI microSD (shared SPI1) + DS3231 (I2C0).
// Standalone bring-up program for the G2 prototype Pico; it is not the clock firmware.
// USB serial: type "help". Runs a full check once at start-up, then shows a live screen.
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#if LIB_PICO_STDIO_USB
#include "pico/stdio_usb.h"
#endif
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "ssd1322.h"
#include "ds3231.h"
#include "sd_spi.h"
#include "sd_fat32.h"
#include "music_catalog.h"
#include "sd_diag.h"
#include "audio_out.h"
#include "player.h"
#include "wifi_test.h"
#include "mic.h"
#include "bme280.h"
#include "keys.h"
#include "leds.h"

#define I2C_SDA 0
#define I2C_SCL 1
#define SD_CS 9
#define TEST_VERSION "g2-hwtest 13"

// RES# should use the RC reset (doc/generations/g2/HARDWARE.md). The documented fallback is
// GP5; an earlier draft used GP6. Pulse both: nothing else is wired to them on this prototype.
static const int8_t oled_reset_gpios[] = {5, 6};

static bool rtc_ok, sd_ok, oled_ready;
// Shared SPI1 clock after SD initialisation: 4 MHz had no margin on the prototype (sd-stress).
static unsigned spi_khz = 2000;
static bool oled_flipped;
static float bme_t, bme_p, bme_h; static bool bme_ok;
static unsigned i2c_devices;
static uint8_t sd_tracks[MUSIC_CATALOG_BYTES];
static unsigned sd_track_count;
static const char *sd_music_dir = "music";
static enum { SCREEN_STATUS, SCREEN_BARS, SCREEN_CHECKER, SCREEN_FRAME } screen = SCREEN_STATUS;

static const char *weekday_name(uint8_t d) {
    static const char *const n[] = {"?", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    return d <= 7 ? n[d] : "?";
}

static void i2c_scan(void) {
    i2c_devices = 0;
    printf("[I2C] scan SDA=GP%d SCL=GP%d 100 kHz:", I2C_SDA, I2C_SCL);
    for (uint8_t a = 0x08; a < 0x78; ++a) {
        uint8_t dummy;
        if (i2c_read_timeout_us(i2c0, a, &dummy, 1, false, 5000) >= 0) {
            printf(" 0x%02X", a); ++i2c_devices;
        }
    }
    printf("%s\n", i2c_devices ? "" : " none (check wiring, pull-ups, 3.3 V)");
    printf("[I2C] expected: 0x68 DS3231; 0x57 is the EEPROM on many DS3231 modules\n");
}

static void rtc_report(void) {
    ds3231_time_t t;
    uint8_t control, status;
    rtc_ok = ds3231_read(&t);
    if (!rtc_ok) { puts("[RTC] DS3231 not responding at 0x68"); return; }
    printf("[RTC] %04u-%02u-%02u %s %02u:%02u:%02u\n", t.year, t.month, t.day, weekday_name(t.weekday),
           t.hour, t.minute, t.second);
    if (ds3231_status(&control, &status))
        printf("[RTC] control=0x%02X status=0x%02X OSF=%s%s\n", control, status, (status & 0x80) ? "1" : "0",
               (status & 0x80) ? " (oscillator stopped: time not valid, set it with rtc-set)" : " (time valid)");
    int temp;
    if (ds3231_temperature(&temp)) printf("[RTC] temperature %d.%02d C\n", temp / 100, abs(temp % 100));
}

static void bme_report(void) {
    if (!bme280_present() && !bme280_init()) return;
    bme_ok = bme280_read(&bme_t, &bme_p, &bme_h);
    if (!bme_ok) { puts("[BME] read failed"); return; }
    if (bme280_has_humidity()) printf("[BME] %.2f C  %.2f hPa  %.1f %%RH\n", bme_t, bme_p, bme_h);
    else printf("[BME] %.2f C  %.2f hPa  (BMP280: no humidity)\n", bme_t, bme_p);
}

static void sd_report(void) {
    gpio_put(SD_CS, 1);
    sd_ok = sd_spi_init_card() && sd_spi_probe_fat();
    if (!sd_ok) { puts("[SD] FAILED (card seated? FAT32? CS GP9, MISO GP8, shared SCK GP10/MOSI GP11)"); return; }
    spi_set_baudrate(spi1, spi_khz * 1000u);
    const sd_spi_info_t *info = sd_spi_info();
    printf("[SD] FAT%u ready, %s, %lu sectors\n", info->fat_type, info->high_capacity ? "SDHC/SDXC" : "SDSC",
           (unsigned long)info->sector_count);
    sd_fat32_list("");
    // G2 card layout (doc/generations/g2/SD_LAYOUT.md): music/, tones/, voices/. G1 cards use 08/.
    sd_music_dir = sd_fat32_list("music") ? "music" : "08";
    sd_track_count = sd_fat32_music_catalog(sd_tracks) ? music_catalog_count(sd_tracks) : 0;
    if (sd_track_count) printf("[SD] folder 08: %u MP3 tracks\n", sd_track_count);
    printf("[SD] play N uses %s/NNN.mp3\n", sd_music_dir);
}

static void draw_status(void) {
    char line[48];
    ds3231_time_t t;
    fb_clear(0);
    bool have_time = ds3231_read(&t);
    if (have_time) {
        snprintf(line, sizeof line, "%02u:%02u:%02u", t.hour, t.minute, t.second);
        fb_text_big(38, 0, line);
        snprintf(line, sizeof line, "%s %02u.%02u.%04u", weekday_name(t.weekday), t.day, t.month, t.year);
    } else snprintf(line, sizeof line, "RTC not responding");
    fb_text_small(0, 37, line, 15);
    int temp;
    if (bme_ok && !mic_active()) {
        if (bme280_has_humidity()) snprintf(line, sizeof line, "%.1fC %.0f%%", bme_t, bme_h);
        else snprintf(line, sizeof line, "%.1fC", bme_t);
        fb_text_small(OLED_W - 7 * (int)strlen(line), 37, line, 12);
    } else if (have_time && ds3231_temperature(&temp)) {
        snprintf(line, sizeof line, "%d.%dC", temp / 100, abs(temp % 100) / 10);
        fb_text_small(OLED_W - 7 * (int)strlen(line), 37, line, 9);
    }
    if (mic_active()) {
        float db = mic_level_dbfs();
        snprintf(line, sizeof line, "MIC %5.1f dB", db);
        int w = (int)((db + 90.0f) * 1.6f);          // -90..0 dBFS -> 0..144 px
        if (w < 0) w = 0;
        if (w > 144) w = 144;
        fb_rect(98, 53, w, 9, 15);
        float pk = mic_peak_dbfs();
        int px = 98 + (int)((pk + 90.0f) * 1.6f);
        if (px > 98 && px < 243) fb_rect(px, 51, 2, 13, 8);
        fb_text_small(0, 51, line, 15);
        ssd1322_flush();
        return;
    }
    if (player_active()) snprintf(line, sizeof line, "%s vol %u%%%s", player_source(), audio_out_get_volume(),
                                  wifi_test_connected() ? " WiFi" : "");
    else if (sd_ok) snprintf(line, sizeof line, "SD OK  %s/", sd_music_dir);
    else snprintf(line, sizeof line, "SD FAILED");
    fb_text_small(0, 51, line, sd_ok ? 10 : 15);
    if (bme_ok) { snprintf(line, sizeof line, "%.0fhPa", bme_p); fb_text_small(OLED_W - 7 * (int)strlen(line), 51, line, 8); }
    else fb_text_small(OLED_W - 7 * (int)strlen(TEST_VERSION), 51, TEST_VERSION, 4);
    ssd1322_flush();
}

static void draw_bars(void) {
    for (int g = 0; g < 16; ++g) fb_rect(g * 16, 0, 16, OLED_H, (uint8_t)g);
    ssd1322_flush();
}

static void draw_checker(void) {
    for (int y = 0; y < OLED_H; ++y)
        for (int x = 0; x < OLED_W; ++x) fb_pixel(x, y, ((x / 8 + y / 8) & 1) ? 15 : 0);
    ssd1322_flush();
}

static void draw_frame(void) {
    fb_clear(0);
    fb_rect(0, 0, OLED_W, 1, 15); fb_rect(0, OLED_H - 1, OLED_W, 1, 15);
    fb_rect(0, 0, 1, OLED_H, 15); fb_rect(OLED_W - 1, 0, 1, OLED_H, 15);
    fb_text_small(4, 4, "top-left", 15);
    fb_text_small(OLED_W - 4 - 7 * 12, OLED_H - 17, "bottom-right", 15);
    fb_text_small(80, 26, "256 x 64 frame", 8);
    ssd1322_flush();
}

static void show(void) {
    if (!oled_ready) return;
    if (screen == SCREEN_BARS) draw_bars();
    else if (screen == SCREEN_CHECKER) draw_checker();
    else if (screen == SCREEN_FRAME) draw_frame();
    else draw_status();
}

static void help(void) {
    puts("Commands: help | all | scan | rtc | rtc-set YYYY MM DD HH MM SS [weekday 1-7] | sd | sd-diag [kHz] | sd-stress | ls [dir]");
    puts("          oled-init | oled-status | oled-bars | oled-checker | oled-frame | oled-allon | oled-normal");
    puts("          oled-contrast 0-255 | oled-invert on|off | oled-flip on|off | oled-off | oled-on");
    puts("          tone [Hz] | play N|path | stop | vol 0-100 | i2s | spi-khz N");
    puts("          bme | mic [seconds] | mic-stop | oled-cmd HEX [HEX...] | keys [seconds] | keys-stop | keys-invert on|off");
    puts("          led-test | led R G B | led-n 1-4 R G B | led-off | led-bright 0-100 | led-fx rainbow|pulse|off");
    puts("          wifi-scan | wifi-join SSID PASSWORD | wifi-load KB/s | wifi | wifi-off  (SSID without spaces)");
}

static void run_all(void) {
    printf("\n=== Pi2Clock G2 hardware test (%s) ===\n", TEST_VERSION);
    puts("Pins: I2C0 GP0/GP1 (DS3231) | SPI1 SCK GP10, MOSI GP11, MISO GP8 | SD CS GP9 | OLED CS GP7, D/C GP3");
    puts("      WS2812 x4: GP2 via 74AHCT125 | I2S MAX98357A: BCLK GP16, LRCLK GP17, DIN GP18 (64 BCLK/frame) | INMP441 SD GP4 | SPI after SD init: 2 MHz");
    i2c_scan();
    rtc_report();
    bme_report();
    sd_report();
    if (!sd_ok) puts("[SD] run sd-diag for a step-by-step trace (sd-diag 100 for a slower clock)");
    printf("[OLED] status screen%s\n", oled_ready ? "" : " (not initialised)");
    screen = SCREEN_STATUS;
    show();
    puts("=== done; type help ===");
}

static void handle(char *line) {
    char *arg = strchr(line, ' ');
    if (arg) *arg++ = 0;
    if (!strcmp(line, "help")) help();
    else if (!strcmp(line, "all")) run_all();
    else if (!strcmp(line, "scan")) i2c_scan();
    else if (!strcmp(line, "rtc")) rtc_report();
    else if (!strcmp(line, "rtc-set")) {
        unsigned y, mo, d, h, mi, s, wd = 0;
        int n = arg ? sscanf(arg, "%u %u %u %u %u %u %u", &y, &mo, &d, &h, &mi, &s, &wd) : 0;
        if (n < 6 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 59 || wd > 7) {
            puts("[RTC] usage: rtc-set 2026 11 28 22 30 00 [weekday 1=Mon..7=Sun]");
            return;
        }
        ds3231_time_t t = {(uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)wd, (uint8_t)h, (uint8_t)mi, (uint8_t)s};
        puts(ds3231_write(&t) ? "[RTC] set; OSF cleared" : "[RTC] write failed");
        rtc_report();
    }
    else if (!strcmp(line, "sd")) sd_report();
    else if (!strcmp(line, "tone")) player_tone(arg ? (unsigned)atoi(arg) : 440u, 44100u);
    else if (!strcmp(line, "play") && arg) {
        char path[24];
        if (isdigit((unsigned char)arg[0])) snprintf(path, sizeof path, "%s/%03d.mp3", sd_music_dir, atoi(arg));
        else snprintf(path, sizeof path, "%s", arg);
        if (!sd_ok) puts("[MP3] card not ready: run sd");
        else player_mp3(path);
    }
    else if (!strcmp(line, "stop")) player_stop();
    else if (!strcmp(line, "vol") && arg) { audio_out_volume((unsigned)atoi(arg)); printf("[I2S] volume %u %% (applies to new blocks)\n", audio_out_get_volume()); }
    else if (!strcmp(line, "i2s")) { player_report(); wifi_test_report(); }
    else if (!strcmp(line, "wifi-scan")) wifi_test_scan();
    else if (!strcmp(line, "bme")) bme_report();
    else if (!strcmp(line, "keys")) { mic_stop(); keys_start(arg ? (unsigned)atoi(arg) : 60u); }
    else if (!strcmp(line, "keys-stop")) keys_stop();
    else if (!strcmp(line, "led-test")) leds_test_start();
    else if (!strcmp(line, "led") && arg) { unsigned r, g, b; if (sscanf(arg, "%u %u %u", &r, &g, &b) == 3) {
        leds_effect("off"); leds_fill((uint8_t)r, (uint8_t)g, (uint8_t)b); leds_show(); printf("[LED] all %u %u %u\n", r, g, b); } }
    else if (!strcmp(line, "led-n") && arg) { unsigned n, r, g, b; if (sscanf(arg, "%u %u %u %u", &n, &r, &g, &b) == 4 && n >= 1 && n <= LED_COUNT) {
        leds_set(n - 1, (uint8_t)r, (uint8_t)g, (uint8_t)b); leds_show(); printf("[LED] LED%u %u %u %u\n", n, r, g, b); } }
    else if (!strcmp(line, "led-off")) leds_effect("off");
    else if (!strcmp(line, "led-bright") && arg) { leds_brightness((unsigned)atoi(arg)); leds_show(); printf("[LED] brightness %u %%\n", leds_get_brightness()); }
    else if (!strcmp(line, "led-fx") && arg) leds_effect(arg);
    else if (!strcmp(line, "keys-invert") && arg) keys_invert(!strcmp(arg, "on"));
    else if (!strcmp(line, "mic")) { screen = SCREEN_STATUS; mic_start(arg ? (unsigned)atoi(arg) : 10u); }
    else if (!strcmp(line, "mic-stop")) mic_stop();
    else if (!strcmp(line, "wifi-join") && arg) {
        char *pass = strchr(arg, ' ');
        if (pass) *pass++ = 0;
        wifi_test_join(arg, pass ? pass : "");   // kept in RAM only, never printed
    }
    else if (!strcmp(line, "wifi-load") && arg) wifi_test_load((unsigned)atoi(arg));
    else if (!strcmp(line, "wifi")) wifi_test_report();
    else if (!strcmp(line, "wifi-off")) wifi_test_off();
    else if (!strcmp(line, "spi-khz") && arg) { unsigned k = (unsigned)atoi(arg); if (k >= 400 && k <= 12000) { spi_khz = k;
        spi_set_baudrate(spi1, k * 1000u); printf("[SPI] bus %lu Hz (SD and OLED)\n", (unsigned long)spi_get_baudrate(spi1)); } }
    else if (!strcmp(line, "sd-stress")) { sd_stress_run(); sd_ok = false; }
    else if (!strcmp(line, "sd-diag")) { sd_diag_run(arg ? (unsigned)atoi(arg) : 400u); sd_ok = false; if (oled_ready && screen == SCREEN_STATUS) draw_status(); }
    else if (!strcmp(line, "ls")) { if (!sd_ok) puts("[SD] run sd first"); else sd_fat32_list(arg ? arg : ""); }
    else if (!strcmp(line, "oled-init")) { ssd1322_init(oled_reset_gpios, 2); ssd1322_flip(oled_flipped); oled_ready = true; show(); puts("[OLED] initialised"); }
    else if (!strcmp(line, "oled-status")) { screen = SCREEN_STATUS; show(); }
    else if (!strcmp(line, "oled-bars")) { screen = SCREEN_BARS; show(); puts("[OLED] 16 grey bars, black left to white right"); }
    else if (!strcmp(line, "oled-checker")) { screen = SCREEN_CHECKER; show(); puts("[OLED] 8x8 checkerboard"); }
    else if (!strcmp(line, "oled-frame")) { screen = SCREEN_FRAME; show(); puts("[OLED] 1-pixel frame and corner labels"); }
    else if (!strcmp(line, "oled-allon")) { ssd1322_all_on(true); puts("[OLED] all pixels on (ignores RAM)"); }
    else if (!strcmp(line, "oled-normal")) { ssd1322_all_on(false); ssd1322_invert(false); puts("[OLED] normal"); }
    else if (!strcmp(line, "oled-contrast") && arg) { int v = atoi(arg); if (v < 0) v = 0; if (v > 255) v = 255;
        ssd1322_contrast((uint8_t)v); printf("[OLED] contrast %d\n", v); }
    else if (!strcmp(line, "oled-invert") && arg) { ssd1322_invert(!strcmp(arg, "on")); puts("[OLED] invert"); }
    else if (!strcmp(line, "oled-flip") && arg) { oled_flipped = !strcmp(arg, "on"); ssd1322_flip(oled_flipped); show();
        printf("[OLED] picture %s\n", oled_flipped ? "rotated 180 degrees" : "normal"); }
    else if (!strcmp(line, "oled-cmd") && arg) {
        // oled-cmd A0 06 11: first hex byte = command, the rest = parameters (D/C high).
        unsigned v[5]; int n = sscanf(arg, "%x %x %x %x %x", &v[0], &v[1], &v[2], &v[3], &v[4]);
        if (n < 1) { puts("[OLED] usage: oled-cmd A0 06 11"); return; }
        uint8_t a[4]; for (int i = 1; i < n; ++i) a[i - 1] = (uint8_t)v[i];
        ssd1322_raw((uint8_t)v[0], a, (unsigned)(n - 1));
        show();
        printf("[OLED] sent %02X with %d parameter byte(s), frame redrawn\n", v[0], n - 1);
    }
    else if (!strcmp(line, "oled-off")) { ssd1322_display(false); puts("[OLED] display off"); }
    else if (!strcmp(line, "oled-on")) { ssd1322_display(true); puts("[OLED] display on"); }
    else if (line[0]) printf("Unknown: %s (type help)\n", line);
}

int main(void) {
    stdio_init_all();
    // Both SPI chip selects idle high before anything uses the shared bus.
    gpio_init(SD_CS); gpio_set_dir(SD_CS, GPIO_OUT); gpio_put(SD_CS, 1);
    ssd1322_pins_idle();
    i2c_init(i2c0, 100000);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C); gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA); gpio_pull_up(I2C_SCL); // weak; the DS3231 module normally has its own pull-ups
    // SPI1 at 4 MHz (the G1 SD speed; the SSD1322 allows up to 10 MHz). sd_spi_init_card re-initialises it.
    spi_init(spi1, 4000000);
    gpio_set_function(8, GPIO_FUNC_SPI); gpio_set_function(10, GPIO_FUNC_SPI); gpio_set_function(11, GPIO_FUNC_SPI);
    ssd1322_init(oled_reset_gpios, 2);
    oled_ready = true;
    audio_out_init();   // I2S: BCLK GP16, LRCLK GP17, DIN GP18
    mic_init();         // INMP441 data GP4 on the same clock
    keys_init();        // encoders GP12-15/19/20, touch keys GP21/22/26/27/28 or MCP23017
    leds_init();        // 4 x WS2812 on GP2 via 74AHCT125
    fb_clear(0); fb_text_small(4, 4, "Pi2Clock G2 hardware test", 15); fb_text_small(4, 20, "waiting for USB serial...", 8);
    ssd1322_flush();
#if LIB_PICO_STDIO_USB
    for (int i = 0; i < 30 && !stdio_usb_connected(); ++i) sleep_ms(100); // up to 3 s for a terminal
#else
    sleep_ms(3000);
#endif
    sleep_ms(300);
    run_all();
    char line[96];
    unsigned len = 0;
    absolute_time_t next = make_timeout_time_ms(1000);
    for (;;) {
        player_service();
        wifi_test_service();
        mic_service();
        keys_service();
        leds_service();
        int c = getchar_timeout_us(player_active() ? 0 : 20000);
        if (c == '\r' || c == '\n') {
            if (len) {
                line[len] = 0;
                // Lower-case only the command word: SSIDs and passwords keep their case.
                for (char *p = line; *p && *p != ' '; ++p) *p = (char)tolower((unsigned char)*p);
                bool secret = !strncmp(line, "wifi-join ", 10);
                printf("> %s\n", secret ? "wifi-join ***" : line);
                handle(line); len = 0;
            }
        } else if (c >= 32 && c < 127 && len < sizeof line - 1) line[len++] = (char)c;
        if (screen == SCREEN_STATUS && oled_ready && absolute_time_diff_us(next, get_absolute_time()) >= 0) {
            next = make_timeout_time_ms(keys_active() ? 250 : mic_active() ? 100 : 1000);
            if (keys_active()) { keys_draw(); continue; }
            static unsigned bme_tick;
            if (bme280_present() && !mic_active() && ++bme_tick % 5u == 0) bme_ok = bme280_read(&bme_t, &bme_p, &bme_h);
            draw_status();
            static unsigned ticks;
            if (player_active() && ++ticks % 10u == 0) { player_report(); if (wifi_test_connected()) wifi_test_report(); }
        }
    }
}
