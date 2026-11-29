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
#include "timers.h"
#include "timer_controls.h"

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
static void show_volume(void) { ui_overlay_volume(muted ? -1 : (int)audio_out_get_volume(), 1500); }

// ---- Two timers (decision 2026-11-29) ----------------------------------------------------
// Screens: the clock (home), the timer view (after any timer action, back home after 10 s),
// the precise H:M:S editor, and the finished-timer notice, which has priority. While a notice
// is shown, the first key press only acknowledges it (its release is swallowed too).
static g2_timer_t timers[G2_TIMER_COUNT];
static unsigned selected;                       // T1 = 0, T2 = 1
static enum { SCREEN_HOME, SCREEN_TIMERS, SCREEN_EDIT } screen = SCREEN_HOME;
static uint64_t screen_until_ms;                // timer view returns home after inactivity
static timer_editor_t editor;
static timer_acceleration_t accel;
static const char *timer_hint;
static int swallow_release = -1;                // key whose release belongs to an acknowledgement
static bool alert_owner;                        // the player plays the timer signal
static uint64_t alert_started_ms;
#define TIMER_VIEW_MS 10000u
#define ALERT_MAX_MS 60000u                     // the sound stops after a minute; screen and LEDs stay

static int finished_index(void) {               // oldest unacknowledged finished timer, or -1
    int best = -1;
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i)
        if (timers[i].state == G2_TIMER_FINISHED && (best < 0 || timers[i].finished_ms < timers[best].finished_ms)) best = (int)i;
    return best;
}

static void show_timers(const char *hint) {
    if (screen != SCREEN_EDIT) screen = SCREEN_TIMERS;
    timer_hint = hint;
    screen_until_ms = to_ms_since_boot(get_absolute_time()) + TIMER_VIEW_MS;
}

static void save_timer_durations(void) {
    bool changed = false;
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i)
        if (settings.timer_s[i] != timers[i].duration_s) { settings.timer_s[i] = timers[i].duration_s; changed = true; }
    if (changed) settings_save(&settings);
}

static void alert_update(uint64_t now) {
    int f = finished_index();
    if (f >= 0 && !alert_owner) {
        // A finishing timer stops music (it does not resume, as decided for G1 timers).
        player_alert((unsigned)f + 1u);          // T1: groups of one beep, T2: groups of two
        alert_owner = true; alert_started_ms = now;
    } else if (alert_owner && (f < 0 || now - alert_started_ms >= ALERT_MAX_MS)) {
        if (player_alerting()) player_stop();
        if (f < 0) alert_owner = false;
    }
    // LEDs: finished = orange groups of N pulses (UI_CONCEPT signal dictionary); running = dim own LED.
    static uint64_t next_led;
    if (now < next_led) return;
    next_led = now + 50u;
    leds_fill(0, 0, 0);
    if (f >= 0) {
        unsigned slot = 300u, n = (unsigned)f + 1u, period = n * slot + 1000u;
        unsigned p = (unsigned)((now - timers[f].finished_ms) % period);
        if (p < n * slot && p % slot < 150u) leds_fill(255, 110, 0);
    } else {
        for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) {
            if (timers[i].state == G2_TIMER_RUNNING) leds_set(i, 0, 40, 60);
            else if (timers[i].state == G2_TIMER_PAUSED) leds_set(i, 60, 40, 0);
        }
    }
    leds_show();
}

static void timers_service(uint64_t now) {
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i)
        if (g2_timer_service(&timers[i], now))
            printf("[TIMER] T%u finished (%lu s)\n", i + 1, (unsigned long)timers[i].started_s);
    alert_update(now);
}

static void handle_timer_input(const input_event_t *e, bool hold) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    g2_timer_t *t = &timers[selected];
    if (screen == SCREEN_EDIT) {
        if (e->type == INPUT_TURN) { timer_editor_rotate(&editor, e->steps > 0 ? 1 : -1); return; }
        if (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS) {
            uint32_t s;
            if (timer_editor_confirm(&editor, &s)) {
                g2_timer_set_duration(t, s);
                save_timer_durations();
                screen = SCREEN_TIMERS;
                show_timers("set");
            }
        } else if (e->key == KEY_MINUS) { if (timer_editor_back(&editor)) { screen = SCREEN_TIMERS; show_timers("cancelled"); } }
        else if (e->key == KEY_TIMER_MODE) { screen = SCREEN_TIMERS; show_timers("cancelled"); }
        return;
    }
    if (e->type == INPUT_TURN) {
        if (t->state != G2_TIMER_STOPPED) { show_timers("stop the timer to change it"); return; }
        unsigned step;
        uint32_t s = t->duration_s;
        for (int n = 0; n < (e->steps < 0 ? -e->steps : e->steps); ++n)
            s = timer_quick_adjust(&accel, s, e->steps > 0 ? 1 : -1, now, &step);
        if (s) g2_timer_set_duration(t, s);
        show_timers(NULL);
        return;
    }
    if (e->key == KEY_TIMER_ENC) {
        if (hold) { g2_timer_reset(t); show_timers("reset"); printf("[TIMER] T%u reset\n", selected + 1); return; }
        bool was_stopped = t->state == G2_TIMER_STOPPED;
        if (g2_timer_toggle(t, now)) {
            if (was_stopped) save_timer_durations();
            printf("[TIMER] T%u %s\n", selected + 1, t->state == G2_TIMER_RUNNING ? (was_stopped ? "started" : "resumed") : "paused");
        }
        show_timers(NULL);
    } else if (e->key == KEY_TIMER_MODE) {
        if (hold) {
            if (t->state != G2_TIMER_STOPPED) { show_timers("stop the timer to edit it"); return; }
            timer_editor_open(&editor, t->duration_s);
            screen = SCREEN_EDIT;
        } else { selected ^= 1u; show_timers(NULL); }
    }
}

static void handle_input(const input_event_t *e) {
    if (e->type == INPUT_TURN) printf("[INPUT] %s %+d\n", inputs_key_name(e->key), e->steps);
    else if (e->type == INPUT_PRESS) printf("[INPUT] %s pressed\n", inputs_key_name(e->key));
    else printf("[INPUT] %s released after %lu ms%s\n", inputs_key_name(e->key), (unsigned long)e->held_ms,
                e->held_ms >= INPUT_LONG_PRESS_MS ? " (long)" : "");
    // A finished timer: the first key press acknowledges it and does nothing else.
    int f = finished_index();
    if (e->type == INPUT_PRESS && f >= 0) {
        g2_timer_acknowledge(&timers[f]);
        swallow_release = e->key;
        printf("[TIMER] T%d acknowledged\n", f + 1);
        if (finished_index() < 0 && alert_owner) { player_stop(); alert_owner = false; }
        return;
    }
    if (e->type == INPUT_RELEASE && swallow_release == (int)e->key) { swallow_release = -1; return; }
    if (e->type == INPUT_PRESS) return;           // actions happen on release (short/long known)
    bool hold = e->type == INPUT_RELEASE && e->held_ms >= INPUT_LONG_PRESS_MS;

    if (e->type == INPUT_TURN && e->key == KEY_VOLUME_ENC) {
        muted = false;
        int v = (int)audio_out_get_volume() + e->steps * 2;
        audio_out_volume((unsigned)(v < 0 ? 0 : v > 100 ? 100 : v));
        settings.volume = (uint8_t)audio_out_get_volume();
        show_volume();
        return;
    }
    if (e->key == KEY_TIMER_ENC || e->key == KEY_TIMER_MODE || screen == SCREEN_EDIT) { handle_timer_input(e, hold); return; }
    if (e->key == KEY_VOLUME_ENC && !hold) {       // mute toggle until G2 has a sound setting
        static unsigned before;
        if (!muted) { before = audio_out_get_volume(); audio_out_volume(0); muted = true; }
        else { audio_out_volume(before ? before : 30u); muted = false; }
        show_volume();
        return;
    }
    if (e->key == KEY_MINUS && screen == SCREEN_TIMERS) { screen = SCREEN_HOME; return; }   // back to the clock
    if (e->key == KEY_ALARM && hold) {             // until 0.3: start/stop music 1 from the card
        if (player_active() && !player_alerting()) player_stop();
        else if (sd_ok && !player_active()) player_mp3("music/001.mp3");
        return;
    }
    ui_overlay(inputs_key_name(e->key), hold ? "long press" : "short press", 800);
}

static void draw(uint64_t now) {
    int f = finished_index();
    if (f >= 0) {
        unsigned more = 0;
        for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) if ((int)i != f && timers[i].state == G2_TIMER_FINISHED) ++more;
        ui_timer_finished((unsigned)f, timers[f].started_s, more, (now / 500u) % 2u == 0);
        return;
    }
    if (ui_overlay_active(now) || screen == SCREEN_HOME) { ui_clock(&view); return; }
    if (screen == SCREEN_EDIT) { ui_timer_editor(selected, &editor); return; }
    if (now >= screen_until_ms) { screen = SCREEN_HOME; ui_clock(&view); return; }
    ui_timers(view.timers, selected, timer_hint);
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
    puts("          play N|path | stop | vol 0-100 | sd | timer 1|2 start|pause|reset|set SECONDS");
    puts("          (timer set works on a stopped timer; reset a paused one first)");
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
    else if (!strcmp(line, "timer") && arg) {
        // timer N start|pause|reset|set SECONDS
        unsigned n = (unsigned)atoi(arg); char *cmd = strchr(arg, ' ');
        if (n < 1 || n > G2_TIMER_COUNT || !cmd) { puts("[TIMER] usage: timer 1|2 start|pause|reset|set SECONDS"); return; }
        g2_timer_t *t = &timers[n - 1]; ++cmd;
        uint64_t now = to_ms_since_boot(get_absolute_time());
        bool ok = !strncmp(cmd, "start", 5) ? (t->state == G2_TIMER_PAUSED ? g2_timer_resume(t, now) : g2_timer_start(t, now)) :
                  !strncmp(cmd, "pause", 5) ? g2_timer_pause(t, now) :
                  !strncmp(cmd, "reset", 5) ? (g2_timer_reset(t), true) :
                  !strncmp(cmd, "set ", 4) ? g2_timer_set_duration(t, (uint32_t)atoi(cmd + 4)) : false;
        selected = n - 1; show_timers(NULL);
        const char *why = ok || strncmp(cmd, "set ", 4) || t->state == G2_TIMER_STOPPED ? "" :
                          " (set needs a stopped timer: timer N reset first)";
        printf("[TIMER] T%u %s: %s%s, %lu s left\n", n, cmd, ok ? "OK" : "refused", why, (unsigned long)g2_timer_remaining_s(t, now));
    }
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
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) g2_timer_init(&timers[i], settings.timer_s[i]);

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
        timers_service(now);
        if (radio_ok) {
            ds1302_datetime_t local;
            if (network_time_service(now, true, true, &local)) network_time_applied(apply_network_time(&local));
        }
        if (now >= next_frame) {
            next_frame = now + (ui_overlay_active(now) || screen != SCREEN_HOME || finished_index() >= 0 ? 100u : 250u);
            view.rtc_ok = rtc_read_local(&view.local, &view.rtc_osf);
            refresh_climate(now);
            update_network_text(now);
            view.network = network_text;
            view.playing = player_active() && !player_alerting() ? player_source() : NULL;
            for (unsigned i = 0; i < G2_TIMER_COUNT; ++i)
                view.timers[i] = (ui_timer_t){timers[i].state, g2_timer_remaining_s(&timers[i], now), timers[i].started_s, timers[i].duration_s};
            draw(now);
        }
    }
}
