// Pi2Clock G2 firmware, skeleton (version 0.1). Clock on the OLED from the DS3231, NTP over
// Wi-Fi (shared network_time module), keys and encoders, MP3 from the card through I2S,
// WS2812, settings in Flash, USB serial commands. See doc/generations/g2/FIRMWARE_PLAN.md.
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#if LIB_PICO_STDIO_USB
#include "pico/stdio_usb.h"
#endif
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "board.h"
#include "device_identity.h"
#include "ssd1322.h"
#include "ds3231.h"
#include "bme280.h"
#include "audio_out.h"
#include "inputs.h"
#include "leds.h"
#include "sd_spi.h"
#include "sd_fat32.h"
#include "clock_time.h"
#include "network_time.h"
#include "player.h"
#include "settings.h"
#include "ui.h"

static g2_settings_t settings;
static bool radio_ok, sd_ok;
static ui_clock_t view;
static char network_text[40];
static uint64_t last_climate_ms;

static bool rtc_read_local(ds1302_datetime_t *out, bool *osf) {
    ds3231_time_t t;
    uint8_t control, status;
    if (!ds3231_read(&t)) return false;
    *out = (ds1302_datetime_t){t.year, t.month, t.day, 0, t.hour, t.minute, t.second};
    uint64_t epoch;
    ds1302_datetime_t norm;   // weekday from the date (1 = Monday), not from the RTC register
    if (clock_datetime_to_utc(out, &epoch) && clock_utc_to_datetime(epoch, &norm)) out->weekday = norm.weekday;
    *osf = ds3231_status(&control, &status) && (status & 0x80);
    return true;
}

static bool rtc_write_local(const ds1302_datetime_t *local) {
    ds3231_time_t t = {local->year, local->month, local->day, local->weekday, local->hour, local->minute, local->second};
    return ds3231_write(&t);   // also clears the oscillator-stop flag
}

// NTP correction: write only when the RTC is off by more than one second (as G1).
static bool apply_network_time(const ds1302_datetime_t *local) {
    ds1302_datetime_t old;
    bool osf;
    uint64_t a, b;
    if (rtc_read_local(&old, &osf) && !osf && clock_datetime_to_utc(&old, &a) && clock_datetime_to_utc(local, &b) &&
        (a > b ? a - b : b - a) <= 1) return true;
    bool ok = rtc_write_local(local);
    printf("[RTC] set from NTP to %04u-%02u-%02u %02u:%02u:%02u %s\n", local->year, local->month, local->day,
           local->hour, local->minute, local->second, ok ? "OK" : "FAILED");
    return ok;
}

static void update_network_text(uint64_t now) {
    if (!radio_ok) { snprintf(network_text, sizeof network_text, "Radio off"); return; }
    network_home_status_t home = network_time_home_status(now);
    network_reference_status_t ref = network_time_reference_status(now);
    const char *wifi = home.state == NETWORK_HOME_READY ? "Wi-Fi" : home.state == NETWORK_HOME_UNCONFIGURED ? "No Wi-Fi set" :
                       home.state == NETWORK_HOME_CONNECTING || home.state == NETWORK_HOME_ADDRESS ? "Wi-Fi..." : "Wi-Fi offline";
    if (ref.synced) snprintf(network_text, sizeof network_text, "%s  NTP %lum ago", wifi, (unsigned long)(ref.sync_age / 60u));
    else snprintf(network_text, sizeof network_text, "%s  NTP waiting", wifi);
}

static void refresh_climate(uint64_t now) {
    if (!bme280_present() || (last_climate_ms && now - last_climate_ms < 5000u)) return;
    last_climate_ms = now;
    view.climate = bme280_read(&view.celsius, &view.hpa, &view.humidity);
    view.humidity_valid = view.climate && bme280_has_humidity();
}

static bool muted;
static void show_volume(void) {
    char b[24];
    snprintf(b, sizeof b, "%u %%", audio_out_get_volume());
    ui_overlay("Volume", muted ? "Muted" : b, 1500);
}

static void handle_input(const input_event_t *e) {
    if (e->type == INPUT_TURN) {
        printf("[INPUT] %s %+d\n", inputs_key_name(e->key), e->steps);
        if (e->key == KEY_VOLUME_ENC) {
            muted = false;
            int v = (int)audio_out_get_volume() + e->steps * 2;
            audio_out_volume((unsigned)(v < 0 ? 0 : v > 100 ? 100 : v));
            settings.volume = (uint8_t)audio_out_get_volume();
            show_volume();
        } else ui_overlay("Timer encoder", e->steps > 0 ? "clockwise" : "counter-clockwise", 800);
        return;
    }
    if (e->type == INPUT_PRESS) { printf("[INPUT] %s pressed\n", inputs_key_name(e->key)); return; }
    bool hold = e->held_ms >= INPUT_LONG_PRESS_MS;
    printf("[INPUT] %s released after %lu ms%s\n", inputs_key_name(e->key), (unsigned long)e->held_ms, hold ? " (long)" : "");
    if (e->key == KEY_VOLUME_ENC && !hold) {      // mute toggle until G2 has a sound setting
        static unsigned before;
        if (!muted) { before = audio_out_get_volume(); audio_out_volume(0); muted = true; }
        else { audio_out_volume(before ? before : 30u); muted = false; }
        show_volume();
        return;
    }
    if (e->key == KEY_ALARM && hold) {            // skeleton: start/stop music 1 from the card
        if (player_active()) player_stop();
        else if (sd_ok) player_mp3("music/001.mp3");
        return;
    }
    ui_overlay(inputs_key_name(e->key), hold ? "long press" : "short press", 800);
}

static bool settings_loaded;
// The start-up text is printed whenever a terminal opens the USB port, so it is never missed
// (0.1.0 printed it once, 1.5 s after reset, before the terminal had reconnected).
static void banner(void) {
    printf("\n=== %s %s (%s %s) ===\n", CLOCK_DEVICE_MODEL, G2_FIRMWARE_VERSION, __DATE__, __TIME__);
    printf("[SETTINGS] %s\n", settings_loaded ? "loaded from Flash" : "defaults (nothing saved yet)");
    printf("[RADIO] %s\n", radio_ok ? "ready" : "unavailable; clock continues offline");
    printf("[INPUT] touch keys %s, polarity %s\n", inputs_mcp_present() ? "on MCP23017" : "on GPIO",
           inputs_touch_inverted() ? "inverted" : "normal");
    printf("[SD] %s\n", sd_ok ? "FAT32 ready (2 MHz)" : "not ready");
}

static void help(void) {
    puts("Commands: help | status | time | rtc-set YYYY MM DD HH MM SS | ntp");
    puts("          wifi SSID PASSWORD | wifi-forget | save");
    puts("          play N|path | stop | vol 0-100 | sd");
    puts("          flip on|off | contrast 0-255 | touch auto|normal|inverted | led R G B | led-off | led-bright 0-100");
}

static void status(void) {
    printf("[STATUS] %s %s (%s %s), radio %s, SD %s, MCP23017 %s, BME280 %s, touch %s\n",
           CLOCK_DEVICE_MODEL, G2_FIRMWARE_VERSION, __DATE__, __TIME__, radio_ok ? "on" : "off", sd_ok ? "FAT32" : "not ready",
           inputs_mcp_present() ? "yes" : "no", bme280_present() ? "yes" : "no", inputs_touch_inverted() ? "inverted" : "normal");
    printf("[STATUS] volume %u %%, OLED %s, Wi-Fi \"%s\" (%s)\n", audio_out_get_volume(), settings.oled_flip ? "flipped" : "normal",
           settings.wifi_ssid, network_text);
    network_time_status();
}

static void sd_start(void) {
    gpio_put(G2_PIN_SD_CS, 1);
    sd_ok = sd_spi_ensure_fat32();
    spi_set_baudrate(spi1, G2_SPI_HZ);    // the SD driver initialises at 4 MHz; the prototype needs 2 MHz
    printf("[SD] %s\n", sd_ok ? "FAT32 ready (2 MHz)" : "not ready");
}

static void handle(char *line) {
    char *arg = strchr(line, ' ');
    if (arg) *arg++ = 0;
    if (!strcmp(line, "help")) help();
    else if (!strcmp(line, "status")) status();
    else if (!strcmp(line, "time")) {
        bool osf;
        ds1302_datetime_t t;
        if (rtc_read_local(&t, &osf)) printf("[RTC] %04u-%02u-%02u %02u:%02u:%02u weekday %u%s\n", t.year, t.month, t.day, t.hour,
                                             t.minute, t.second, t.weekday, osf ? " (OSF: not set)" : "");
        else puts("[RTC] not responding");
    } else if (!strcmp(line, "rtc-set") && arg) {
        unsigned y, mo, d, h, mi, s;
        ds1302_datetime_t t;
        if (sscanf(arg, "%u %u %u %u %u %u", &y, &mo, &d, &h, &mi, &s) == 6 &&
            (t = (ds1302_datetime_t){(uint16_t)y, (uint8_t)mo, (uint8_t)d, 0, (uint8_t)h, (uint8_t)mi, (uint8_t)s},
             clock_berlin_local_valid(&t))) {
            puts(rtc_write_local(&t) ? "[RTC] set" : "[RTC] write failed");
            if (radio_ok) network_time_manual_adjusted();
        } else puts("[RTC] usage: rtc-set 2026 11 29 18 30 00 (local time)");
    } else if (!strcmp(line, "ntp")) { if (radio_ok) network_time_request(); }
    else if (!strcmp(line, "wifi") && arg) {
        char *pass = strchr(arg, ' ');
        if (pass) *pass++ = 0;
        snprintf(settings.wifi_ssid, sizeof settings.wifi_ssid, "%s", arg);
        snprintf(settings.wifi_password, sizeof settings.wifi_password, "%s", pass ? pass : "");
        if (radio_ok) network_time_configure_profiles(settings.wifi_ssid, settings.wifi_password, "", "");
        settings_save(&settings);
    } else if (!strcmp(line, "wifi-forget")) {
        settings.wifi_ssid[0] = settings.wifi_password[0] = 0;
        if (radio_ok) network_time_configure_profiles("", "", "", "");
        settings_save(&settings);
    } else if (!strcmp(line, "save")) settings_save(&settings);
    else if (!strcmp(line, "sd")) sd_start();
    else if (!strcmp(line, "play") && arg) {
        char path[32];
        if (isdigit((unsigned char)arg[0])) snprintf(path, sizeof path, "music/%03d.mp3", atoi(arg));
        else snprintf(path, sizeof path, "%s", arg);
        if (sd_ok) player_mp3(path); else puts("[MP3] card not ready (sd)");
    } else if (!strcmp(line, "stop")) player_stop();
    else if (!strcmp(line, "vol") && arg) { audio_out_volume((unsigned)atoi(arg)); settings.volume = (uint8_t)audio_out_get_volume(); show_volume(); }
    else if (!strcmp(line, "flip") && arg) { settings.oled_flip = !strcmp(arg, "on"); ssd1322_flip(settings.oled_flip); }
    else if (!strcmp(line, "contrast") && arg) { settings.oled_contrast = (uint8_t)atoi(arg); ssd1322_contrast(settings.oled_contrast); }
    else if (!strcmp(line, "touch") && arg) {
        settings.touch_polarity = !strcmp(arg, "normal") ? TOUCH_NORMAL : !strcmp(arg, "inverted") ? TOUCH_INVERTED : TOUCH_AUTO;
        inputs_set_polarity((touch_polarity_t)settings.touch_polarity);
    } else if (!strcmp(line, "led") && arg) {
        unsigned r, g, b;
        if (sscanf(arg, "%u %u %u", &r, &g, &b) == 3) { leds_fill((uint8_t)r, (uint8_t)g, (uint8_t)b); leds_show(); }
    } else if (!strcmp(line, "led-off")) { leds_fill(0, 0, 0); leds_show(); }
    else if (!strcmp(line, "led-bright") && arg) { leds_brightness((unsigned)atoi(arg)); settings.led_brightness = (uint8_t)leds_get_brightness(); leds_show(); }
    else if (line[0]) printf("Unknown: %s (help)\n", line);
}

static void poll_serial(void) {
    static char line[128];
    static unsigned len;
    int c;
    while ((c = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        if (c == '\r' || c == '\n') {
            if (!len) continue;
            line[len] = 0;
            for (char *p = line; *p && *p != ' '; ++p) *p = (char)tolower((unsigned char)*p);
            printf("> %s\n", !strncmp(line, "wifi ", 5) ? "wifi ***" : line);   // never echo the password
            handle(line);
            len = 0;
        } else if (c >= 32 && c < 127 && len < sizeof line - 1) line[len++] = (char)c;
    }
}

int main(void) {
    stdio_init_all();
    gpio_init(G2_PIN_SD_CS); gpio_set_dir(G2_PIN_SD_CS, GPIO_OUT); gpio_put(G2_PIN_SD_CS, 1);
    ssd1322_pins_idle();
    i2c_init(i2c0, 400000);
    gpio_set_function(G2_PIN_I2C_SDA, GPIO_FUNC_I2C); gpio_set_function(G2_PIN_I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(G2_PIN_I2C_SDA); gpio_pull_up(G2_PIN_I2C_SCL);
    spi_init(spi1, G2_SPI_HZ);
    gpio_set_function(G2_PIN_SPI_MISO, GPIO_FUNC_SPI); gpio_set_function(G2_PIN_SPI_SCK, GPIO_FUNC_SPI);
    gpio_set_function(G2_PIN_SPI_MOSI, GPIO_FUNC_SPI);

    bool loaded = settings_load(&settings);
    static const int8_t oled_reset[] = {G2_PIN_OLED_RESET};
    ssd1322_init(oled_reset, G2_PIN_OLED_RESET >= 0 ? 1 : 0);
    ssd1322_flip(settings.oled_flip);
    ssd1322_contrast(settings.oled_contrast);
    ui_splash(CLOCK_DEVICE_MODEL, "version " G2_FIRMWARE_VERSION);

    // Radio first: cyw43_arch_init loads the chip firmware and blocks (742 ms gap in the bring-up test).
    radio_ok = cyw43_arch_init() == PICO_OK;
    network_time_init(radio_ok);
    if (radio_ok && settings.wifi_ssid[0]) network_time_configure_profiles(settings.wifi_ssid, settings.wifi_password, "", "");

    bme280_init();
    inputs_init((touch_polarity_t)settings.touch_polarity);
    audio_out_init();
    audio_out_volume(settings.volume);
    leds_init();
    leds_brightness(settings.led_brightness);
    sd_start();

    settings_loaded = loaded;

    uint64_t next_frame = 0;
    for (;;) {
        uint64_t now = to_ms_since_boot(get_absolute_time());
        static bool terminal;
#if LIB_PICO_STDIO_USB
        bool connected = stdio_usb_connected();
#else
        bool connected = true;
#endif
        if (connected && !terminal) { sleep_ms(100); banner(); help(); }
        terminal = connected;
        poll_serial();
        input_event_t ev;
        while (inputs_poll(&ev)) handle_input(&ev);
        player_service();
        if (radio_ok) {
            ds1302_datetime_t local;
            if (network_time_service(now, true, true, &local)) network_time_applied(apply_network_time(&local));
        }
        if (now >= next_frame) {
            next_frame = now + (ui_overlay_active(now) ? 100u : 250u);
            view.rtc_ok = rtc_read_local(&view.local, &view.rtc_osf);
            refresh_climate(now);
            update_network_text(now);
            view.network = network_text;
            view.playing = player_active() ? player_source() : NULL;
            ui_clock(&view);
        }
    }
}
