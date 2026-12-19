// Pi2Clock G2 firmware. Clock on the OLED from the DS3231, NTP over Wi-Fi (shared network_time
// module), keys and encoders, MP3 from the card through I2S, WS2812, settings in Flash, two
// timers (0.2), alarms and birthdays (0.3), USB serial commands.
// See doc/generations/g2/FIRMWARE_PLAN.md and UI_CONCEPT.md.
#include <ctype.h>
#include <stdio.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#if LIB_PICO_STDIO_USB
#include "pico/stdio_usb.h"
#endif
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "hardware/clocks.h"
#include "board.h"
#include "device_identity.h"
#include "ssd1322.h"
#include "ds3231.h"
#include "bme280.h"
#include "audio_out.h"
#include "inputs.h"
#include "leds.h"
#include "sd_spi.h"
#include "card.h"
#include "ff.h"
#include "clock_time.h"
#include "network_time.h"
#include "player.h"
#include "settings.h"
#include "ui.h"
#include "timers.h"
#include "timer_controls.h"
#include "alarms.h"
#include "birthday.h"
#include "library.h"
#include "music_sleep.h"
#include "i18n.h"
#include "signals.h"
#include "menu.h"
#include "chimes.h"
#include "speech.h"
#include "led_level.h"
#include "mic.h"
#include "kws.h"
#include "pico/flash.h"
#include "hardware/flash.h"
#include <math.h>
#include "quiet.h"
#ifdef G2_ENABLE_BT
#include "clock_a2dp_control.h"
#include "pcm_ring.h"
#include "pico/async_context.h"
int btstack_main(int argc, const char *argv[]);
#endif
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "wifi_direct.h"
#include "pico/rand.h"
#include "pico/unique_id.h"

static g2_settings_t settings;
static bool radio_ok, sd_ok;
static ui_clock_t view;
static char network_text[80];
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
    if (!radio_ok) { snprintf(network_text, sizeof network_text, "%s", T(T_RADIO_OFF)); return; }
    network_home_status_t home = network_time_home_status(now);
    network_reference_status_t ref = network_time_reference_status(now);
    const char *wifi = T(home.state == NETWORK_HOME_READY ? T_WIFI_OK : home.state == NETWORK_HOME_UNCONFIGURED ? T_WIFI_NONE :
                         home.state == NETWORK_HOME_CONNECTING || home.state == NETWORK_HOME_ADDRESS ? T_WIFI_JOINING : T_WIFI_OFFLINE);
    if (ref.synced) snprintf(network_text, sizeof network_text, T(T_NTP_AGO), wifi, (unsigned long)(ref.sync_age / 60u));
    else snprintf(network_text, sizeof network_text, T(T_NTP_WAIT), wifi);
}

static void refresh_climate(uint64_t now) {
    if (!bme280_present() || (last_climate_ms && now - last_climate_ms < 5000u)) return;
    last_climate_ms = now;
    view.climate = bme280_read(&view.celsius, &view.hpa, &view.humidity);
    view.humidity_valid = view.climate && bme280_has_humidity();
}

// The music volume is settings.volume. Alarms have their own volume (settings.alarm_volume, optional
// 10 s fade-in). Quiet mode (0.8.0, app/quiet.h) replaced "mute": the volume encoder press switches it,
// the quiet hours switch it on, and each event does what the user chose for it (sound and light,
// light only, nothing). apply_volume() derives the output gain from the current owner every loop.
static quiet_t quiet;
static quiet_action_t qa(quiet_event_t e);
static enum { SCREEN_HOME, SCREEN_TIMERS, SCREEN_EDIT, SCREEN_ALARMS, SCREEN_ALARM_EDIT, SCREEN_ALARM_VOLUME,
              SCREEN_PLAYER, SCREEN_MENU, SCREEN_COLLECTIONS, SCREEN_TEST, SCREEN_BT_LIST, SCREEN_NET_LIST } screen = SCREEN_HOME;
static void show_volume(void) { ui_overlay_volume((int)settings.volume, 1500); }
static quiet_action_t qa(quiet_event_t e) { return quiet_action(&quiet, settings.quiet_actions, e); }

// ---- Alarms and birthdays (0.3, scheme approved 2026-11-29), state --------------------------
static g2_alarms_t alarms;
static g2_alarm_editor_t alarm_editor;
static unsigned alarm_selected;                 // 0..4 alarms, 5 = alarm volume row
static const char *alarm_hint;
static bool alarm_preview;                      // the editor or the volume screen plays the sound
static uint64_t preview_started_ms;
static unsigned volume_draft;
static bool ramp_draft;
static int ring_volume = -1;                    // changed with the volume encoder (this ring only)
static uint16_t ring_choice[CLOCK_ALARM_COUNT];  // library track + 1 of the occurrence (0 = signal), kept through snooze
static uint16_t random_previous[CLOCK_ALARM_COUNT];
static library_t lib;                            // music on the card (0.7.0, app/library.h)
static uint16_t birthday_mask;                  // birthday notices not yet acknowledged
static uint64_t birthday_since_ms;
static bool birthday_melody_pending, birthday_melody_playing;
static void leds_update(uint64_t now, int finished);

static const player_note_t alarm_signal[] = {{784, 120}, {0, 60}, {1047, 120}, {0, 60}, {1319, 220}, {0, 600}};
// "Happy Birthday to You": the melody of "Good Morning to All" (1893, public domain), 3/4.
enum { N_G4 = 392, N_A4 = 440, N_B4 = 494, N_C5 = 523, N_D5 = 587, N_E5 = 659, N_F5 = 698, N_G5 = 784 };
static const player_note_t birthday_melody[] = {
    {N_G4, 300}, {N_G4, 100}, {N_A4, 400}, {N_G4, 400}, {N_C5, 400}, {N_B4, 800}, {0, 150},
    {N_G4, 300}, {N_G4, 100}, {N_A4, 400}, {N_G4, 400}, {N_D5, 400}, {N_C5, 800}, {0, 150},
    {N_G4, 300}, {N_G4, 100}, {N_G5, 400}, {N_E5, 400}, {N_C5, 400}, {N_B4, 400}, {N_A4, 800}, {0, 150},
    {N_F5, 300}, {N_F5, 100}, {N_E5, 400}, {N_C5, 400}, {N_D5, 400}, {N_C5, 1200}};
#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

static bool audio_reserved(void) { return alarms.ringing >= 0 || birthday_melody_playing || alarm_preview; }

// Hourly chime, half-hour signal (0.6.0). A chime plays its steps one after another; anything else
// that takes the player (alarm, timer, music) ends it. Files: PI2CLOCK/sounds/chimes/ (SD_LAYOUT.md).
// The steps of app/chimes.c are resolved into actions when the chime starts (which files exist), so
// consecutive WAV files are chained without a gap (0.6.2; 0.6.1 stopped and restarted the I2S
// output between strikes, which clicked).
typedef enum { ACT_WAV, ACT_BELL, ACT_BEEP2, ACT_BEEP1 } chime_act_kind_t;
typedef struct { chime_act_kind_t kind; uint8_t count; char file[16]; } chime_action_t;
static struct {
    bool on, preview;
    chime_action_t act[CHIME_MAX_STEPS];
    unsigned n, i;
    char source[128];              // what the player plays for the chime (to notice a takeover)
} chime;
static int chime_volume_draft = -1;  // SETTINGS → Звук → signal volume being changed
static int menu_vol_draft = -1;      // 1.2.0: Звук → volume (speech and music) being changed
static int menu_alarm_vol = -1, menu_alarm_ramp = -1;   // 1.2.0: Звук → alarm volume / fade-in being changed
// Crackle diagnosis (0.6.5): switch off one activity at a time while a sound plays (`iso`).
static bool iso_display, iso_leds, iso_wifi;
// Pin drive (0.6.7, from the 0.6.6 diagnosis): the fast, strong edges of the SPI bus (card and display)
// crackled in the speaker; 2 mA with slow edges on SPI and I2S removed it. Set at start; `pad-drive`
// changes it until the next restart.
static const uint spi_pins[] = {G2_PIN_SPI_SCK, G2_PIN_SPI_MOSI, G2_PIN_SD_CS, G2_PIN_OLED_CS, G2_PIN_OLED_DC};
static const uint i2s_pins[] = {G2_PIN_I2S_BCLK, G2_PIN_I2S_BCLK + 1, G2_PIN_I2S_DIN};
static void pads_set(const uint *pins, unsigned count, enum gpio_drive_strength d, enum gpio_slew_rate sr) {
    for (unsigned i = 0; i < count; ++i) { gpio_set_drive_strength(pins[i], d); gpio_set_slew_rate(pins[i], sr); }
}
static bool sd_load;                  // 0.6.6: read card sectors continuously (WAV-like bus traffic) during a tone
static void sd_load_service(void) {
    static uint8_t buf[512];
    static uint32_t lba;
    if (!sd_load || !sd_ok) return;
    if (!player_active() || (strncmp(player_source(), "tone", 4) && strncmp(player_source(), "bell", 4))) { sd_load = false; puts("[ISO] sd-load stopped"); return; }
    for (int k = 0; k < 2; ++k) { sd_spi_read_sector(lba, buf); lba = (lba + 1u) % 4096u; }   // ~5x a WAV's data rate at most
}

// Speech at its own volume (0.14.0: the hour spoken by the chime at the signal volume); -1: the music volume.
static int say_vol = -1, say_next_vol = -1;
static int demo_vol = -1;                         // Check → Голос и сигналы: the alarm ring at the alarm volume (0.14.8)
static bool say_active(void);
static void apply_volume(uint64_t now) {
    unsigned v;
    if (alarms.ringing >= 0 && !quiet_sound(qa(QE_ALARM))) v = 0;    // quiet mode: the alarm only lights
    else if (alarms.ringing >= 0)
        v = ring_volume >= 0 ? (unsigned)ring_volume :
            g2_alarm_ramp_volume(settings.alarm_volume, settings.alarm_ramp,
                                 now > alarms.ring_started_ms ? now - alarms.ring_started_ms : 0);
    else if (alarm_preview) {
        unsigned av = settings.alarm_volume;
        bool ar = settings.alarm_ramp;
        if (screen == SCREEN_ALARM_VOLUME) { av = volume_draft; ar = ramp_draft; }
        else {                                            // the menu edits one of them at a time (1.2.0)
            if (menu_alarm_vol >= 0) av = (unsigned)menu_alarm_vol;
            if (menu_alarm_ramp >= 0) ar = menu_alarm_ramp != 0;
        }
        v = g2_alarm_ramp_volume(av, ar, now > preview_started_ms ? now - preview_started_ms : 0);
    } else if (demo_vol >= 0) v = (unsigned)demo_vol;
    else if (say_vol >= 0 && say_active()) v = (unsigned)say_vol;
    else if (menu_vol_draft >= 0) v = (unsigned)menu_vol_draft;      // the volume being set in the menu: music and its beep
    else if (chime.on) v = chime_volume_draft >= 0 ? (unsigned)chime_volume_draft : settings.chime_volume;
    else v = settings.volume;            // music, timer signal (not started when quiet mode says light only)
    if (v != audio_out_get_volume()) audio_out_volume(v);
}

// ---- Two timers (decision 2026-11-29) ----------------------------------------------------
// Screens: the clock (home), the timer view (after any timer action, back home after 10 s),
// the precise H:M:S editor, and the finished-timer notice, which has priority. While a notice
// is shown, the first key press only acknowledges it (its release is swallowed too).
static g2_timer_t timers[G2_TIMER_COUNT];
static unsigned selected;                       // T1 = 0, T2 = 1
static uint64_t screen_until_ms;                // timer view returns home after inactivity
static timer_editor_t editor;
static timer_acceleration_t accel;
static const char *timer_hint;
static int swallow_release = -1;                // key whose release belongs to an acknowledgement
static bool alert_owner;                        // the player plays the timer signal
static uint64_t alert_started_ms;
#define TIMER_VIEW_MS 10000u
#define EDITOR_IDLE_MS 60000u                   // an editor left alone is cancelled (draft discarded)
static uint64_t last_input_ms;
#define ALERT_MAX_MS 60000u                     // the sound stops after a minute; screen and LEDs stay

static bool say_holds_alert(void);              // the finish announcement plays before the signal (0.13.8)
static void say_phrase(const char *path, const char *what, bool by_user);   // confirmations (0.13.9)
static void say_birthday(unsigned index, unsigned age);                     // before the melody (0.13.9)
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

// Where a sound goes (0.9.1, "as in G1": per event). The route holds for the next start only, so key
// clicks and beeps always stay on the clock; without a connected speaker everything plays on the clock.
enum { BR_MUSIC, BR_CHIME, BR_ALARM, BR_TIMER };
static void route_next(unsigned event) { player_route_bt(settings.bt_route[event] != 0); }

// ---- Bluetooth speaker (0.9.1): implemented with the USB commands below ---------------------
static void bt_set_volume(uint8_t level);
static unsigned bt_state(void);                 // 0 none chosen or switched off, 1 connecting, 2 connected
static void bt_list_open(void);
static void bt_connect_toggle(void);
static void bt_forget(void);
static bool bt_volume_turn(int steps);
static void net_list_open(void);
#ifdef G2_ENABLE_BT
static void bt_web_service(void);
static async_context_t *bt_lock(void);
static void bt_unlock(async_context_t *c);
#endif          // the volume encoder sets the speaker volume when it plays

static void alert_update(uint64_t now) {
    int f = finished_index();
    bool sound = quiet_sound(qa(QE_TIMER));
    if (f >= 0 && !alert_owner && sound && !audio_reserved() && !say_holds_alert()) {
        // A finishing timer stops music (it does not resume, as decided for G1 timers).
        route_next(BR_TIMER);
        player_alert((unsigned)f + 1u);          // T1: groups of one beep, T2: groups of two
        player_route_bt(false);
        alert_owner = true; alert_started_ms = now;
    } else if (f >= 0 && alert_owner && sound && !player_active() && now - alert_started_ms < ALERT_MAX_MS) {
        player_alert((unsigned)f + 1u);          // the speaker was lost (0.9.1): go on with the clock speaker
    } else if (alert_owner && (f < 0 || !sound || now - alert_started_ms >= ALERT_MAX_MS)) {
        if (player_alerting()) player_stop();
        if (f < 0) alert_owner = false;
    }
    leds_update(now, f);
}

// Status strip (0.4.4, variant A): Wi-Fi icon with signal strength, blinking while connecting,
// crossed when the network is lost ("Нет сети"); nothing when no network is set. "Время не
// сверено" when Wi-Fi is set but the clock has not been compared with the Internet for a day.
static int32_t rssi = -100;                     // also shown in the SETTINGS menu (Network)

// ---- Wi-Fi: two home networks or the clock's own network "Директ" (0.10.0, as G1's phone page) ----
// Home: network_time tries the first, then the other saved network. When neither answers for a minute
// (or none is saved) the clock opens its own network with the setup page, and tries the home networks
// again every 5 minutes while no phone is connected. "Директ" chosen in the menu stays after a restart.
// A network added on the page is tried for up to 45 s and saved only when it connects.
#define NET_HOME_WAIT_MS 90000u          // 0.10.1: 60 s; at start 120 s (the radio also brings up Bluetooth)
#define NET_BOOT_WAIT_MS 120000u
#define NET_RETRY_MS 300000u
static struct {
    bool direct, auto_direct, trial_auto, trial_from_direct, off;   // off: Wi-Fi off (0.13.1)
    uint64_t home_since_ms, retry_ms, publish_ms;
    int trial;                                  // 0 none, 1 about to start, 2 connecting
    uint64_t trial_ms;
    unsigned trial_slot;
    wd_net_t cand;
    wd_result_t result;
    char result_ssid[33];
    char ap_ssid[24];
} net;
static bool net_saved(unsigned i) { return (i ? settings.wifi2_ssid : settings.wifi_ssid)[0] != 0; }
static bool net_any(void) { return net_saved(0) || net_saved(1); }
static void net_profiles(unsigned first) {
    network_time_configure_profiles_from(settings.wifi_ssid, settings.wifi_password, settings.wifi2_ssid,
                                         settings.wifi2_password, first);
}
static bool net_announce_home;                  // say "Wi-Fi подключён" when this switch succeeds (0.13.9)
static void net_home(unsigned first, uint64_t now) {
    net.off = false;
    net_announce_home = now > 20000u;            // not the first join after a start
    if (wd_active()) wd_stop();
    network_time_suspend_home(false);
    net_profiles(first);
    net.direct = false; net.home_since_ms = now;
    printf("[WIFI] home network %u first\n", first + 1u);
}
static void net_direct(bool automatic, uint64_t now) {
    if (!settings.ap_password[0]) {
        snprintf(settings.ap_password, sizeof settings.ap_password, "%08lu", (unsigned long)(get_rand_32() % 100000000u));
        settings_save(&settings);
    }
    network_time_suspend_home(true);
    net.off = false;
    net_announce_home = false;
    net.direct = wd_start(net.ap_ssid, settings.ap_password);
    if (net.direct && now > 20000u)              // not the Direct chosen before a restart (0.13.9)
        say_phrase(automatic ? "phrases/wifi.disconnected.wav" : "phrases/wifi.ap_enabled.wav",
                   automatic ? "no home network" : "clock network", !automatic);
    net.auto_direct = automatic;
    net.retry_ms = now + NET_RETRY_MS;
    if (!net.direct) { network_time_suspend_home(false); net.home_since_ms = now; }
    printf("[WIFI] direct mode %s (%s)\n", net.direct ? "on" : "FAILED", automatic ? "no home network answered" : "chosen");
}
// Wi-Fi off (0.13.1, user): neither the home networks nor the clock's network; no time sync and no
// page. Bluetooth keeps working. Back on only from the clock menu (Settings > Network).
static void net_off(void) {
    if (net.trial) {                              // a new network being tried is dropped too (0.13.2)
        net.trial = 0; net.result = WD_RESULT_NONE;
        memset(&net.cand, 0, sizeof net.cand);
        puts("[WIFI] trial of the new network cancelled");
    }
    if (wd_active()) wd_stop();
    network_time_suspend_home(true);
    cyw43_arch_lwip_begin();
    cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    cyw43_arch_lwip_end();
    net.direct = false; net.auto_direct = false; net.off = true;
    puts("[WIFI] Wi-Fi off");
}
static void net_boot(uint64_t now) {
    if (!radio_ok) return;
    char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    pico_get_unique_board_id_string(id, sizeof id);
    snprintf(net.ap_ssid, sizeof net.ap_ssid, "Pi2Clock-%s", id + strlen(id) - 4);
    wd_init();
    if (settings.wifi_mode == 2u) net_off();
    else if (settings.wifi_mode == 1u || !net_any()) net_direct(settings.wifi_mode != 1u, now);
    else { net_profiles(settings.wifi_first); net.home_since_ms = now + (NET_BOOT_WAIT_MS - NET_HOME_WAIT_MS); }
}
static void net_forget(unsigned slot) {
    if (slot == 0u) {
        memcpy(settings.wifi_ssid, settings.wifi2_ssid, sizeof settings.wifi_ssid);
        memcpy(settings.wifi_password, settings.wifi2_password, sizeof settings.wifi_password);
    }
    memset(settings.wifi2_ssid, 0, sizeof settings.wifi2_ssid);
    memset(settings.wifi2_password, 0, sizeof settings.wifi2_password);
    settings.wifi_first = 0;
    settings_save(&settings);
    net_profiles(0);
    printf("[WIFI] home network %u forgotten (***)\n", slot + 1u);
}
static void net_publish(void) {
    wd_view_t v;
    memset(&v, 0, sizeof v);
    snprintf(v.ap_ssid, sizeof v.ap_ssid, "%s", net.ap_ssid);
    snprintf(v.saved[0], sizeof v.saved[0], "%s", settings.wifi_ssid);
    snprintf(v.saved[1], sizeof v.saved[1], "%s", settings.wifi2_ssid);
    v.current = settings.wifi_first;
    v.connected = v.joining = -1;
    if (!net.direct && !net.off) {
        network_home_state_t st = network_time_home_status(to_ms_since_boot(get_absolute_time())).state;
        int at = (int)network_time_profile_index();
        if (st == NETWORK_HOME_READY) v.connected = at;
        else if (st == NETWORK_HOME_CONNECTING || st == NETWORK_HOME_ADDRESS) v.joining = at;
    }
    v.result = net.result;
    snprintf(v.result_ssid, sizeof v.result_ssid, "%s", net.result_ssid);
    snprintf(v.version, sizeof v.version, "%s", G2_FIRMWARE_VERSION);
    v.direct = net.direct;
    wd_publish(&v);
}
// Wi-Fi power saving (0.12.1, as G1): the driver's default (PM2) lets the radio sleep between beacons,
// which made the page answer 2-3 s late at home. Off while the page is used (a request in the last
// minute) or a Bluetooth speaker streams; the default otherwise.
static void wifi_pm_service(uint64_t now) {
    static uint32_t seen_requests;
    static uint64_t page_until_ms;
    static int applied = -1;
    static uint32_t applied_itf;
    uint32_t r = wd_requests();
    if (r != seen_requests) { seen_requests = r; page_until_ms = now + 60000u; }
    uint32_t itf = cyw43_state.itf_state;
    if (!itf) { applied = -1; return; }
    bool fast = now < page_until_ms;
#ifdef G2_ENABLE_BT
    { async_context_t *c = bt_lock(); fast = fast || clock_a2dp_stream_active(); bt_unlock(c); }
#endif
    static uint64_t retry_ms;
    if (applied == (int)fast && itf == applied_itf) return;
    if (now < retry_ms) return;
    cyw43_arch_lwip_begin();
    int rc = cyw43_wifi_pm(&cyw43_state, fast ? CYW43_NONE_PM : CYW43_PERFORMANCE_PM);
    cyw43_arch_lwip_end();
    // remembered only when the driver took it; otherwise tried again in 5 s (0.13.2, audit 8)
    if (rc == 0) { applied = fast; applied_itf = itf; retry_ms = 0; } else { applied = -1; retry_ms = now + 5000u; }
    printf("[WIFI-PM] power saving %s (%s), result %d\n", fast ? "off" : "on", fast ? "page or speaker in use" : "idle", rc);
}
static void net_service(uint64_t now) {
    if (!radio_ok) return;
    wd_service(now);
    wifi_pm_service(now);
    bool ready = network_time_home_status(now).state == NETWORK_HOME_READY;
    wd_request_t r;
    if (net.trial == 0 && wd_take_request(&r)) {
        if (r.kind == WD_REQ_FORGET) net_forget(r.slot);
        else if (r.kind == WD_REQ_ADD) {
            unsigned slot = !strcmp(r.net.ssid, settings.wifi_ssid) ? 0u : !strcmp(r.net.ssid, settings.wifi2_ssid) ? 1u :
                            !net_saved(0) ? 0u : !net_saved(1) ? 1u : 2u;
            snprintf(net.result_ssid, sizeof net.result_ssid, "%s", r.net.ssid);
            if (slot > 1u) { net.result = WD_RESULT_FULL; puts("[WIFI] page: two networks saved already"); }
            else {
                net.cand = r.net; net.trial_slot = slot; net.trial = 1; net.trial_ms = now + 3000u;
                net.trial_auto = net.auto_direct; net.trial_from_direct = net.direct;
                net.result = WD_RESULT_TESTING;
                printf("[WIFI] page: new home network *** for place %u, trying in 3 s\n", slot + 1u);
            }
        }
        memset(&r, 0, sizeof r);
        net_publish();
    }
    if (net.trial == 1 && now >= net.trial_ms) {        // the page got its answer: leave the clock's network
        if (wd_active()) wd_stop();
        network_time_suspend_home(false);
        network_time_configure_profiles(net.cand.ssid, net.cand.password, "", "");
        net.direct = false; net.trial = 2; net.trial_ms = now + 45000u;
        puts("[WIFI] trying the new home network");
        return;
    }
    if (net.trial == 2) {
        if (ready) {
            char *ss = net.trial_slot ? settings.wifi2_ssid : settings.wifi_ssid;
            char *pw = net.trial_slot ? settings.wifi2_password : settings.wifi_password;
            memcpy(ss, net.cand.ssid, sizeof net.cand.ssid);
            memcpy(pw, net.cand.password, sizeof net.cand.password);
            settings.wifi_first = (uint8_t)net.trial_slot; settings.wifi_mode = 0;
            settings_save(&settings);
            network_time_adopt_profiles(settings.wifi_ssid, settings.wifi_password, settings.wifi2_ssid, settings.wifi2_password,
                                        net.trial_slot);
            net.result = WD_RESULT_OK; net.trial = 0; net.auto_direct = false; net.home_since_ms = now;
            memset(&net.cand, 0, sizeof net.cand);
            ui_overlay(T(T_M_NETWORK), T(T_NET_SAVED_OK), 3000);
            printf("[WIFI] new home network connected and saved as %u\n", net.trial_slot + 1u);
        } else if (now >= net.trial_ms) {
            net.result = WD_RESULT_FAILED; net.trial = 0;
            memset(&net.cand, 0, sizeof net.cand);
            if (net.trial_from_direct) { net_profiles(settings.wifi_first); net_direct(net.trial_auto, now); }
            else net_home(settings.wifi_first, now);            // the page was opened at home (0.10.1)
            ui_overlay(T(T_M_NETWORK), T(T_NET_FAILED), 3000);
            printf("[WIFI] new home network did not connect in 45 s: not saved, back to the %s\n",
                   net.trial_from_direct ? "clock's network" : "home network");
        }
        return;
    }
    static bool ready_logged;
    if (ready && !ready_logged) {
        ready_logged = true;
        printf("[WIFI] home network ready %.1f s after start\n", now / 1000.0);
    }
    if (ready && net_announce_home && !net.direct) {
        net_announce_home = false;
        say_phrase("phrases/wifi.connected.wav", "home network", false);   // "Wi-Fi подключён."
    }
    if (net.off) {
        // Wi-Fi off: no automatic Direct
    } else if (!net.direct) {
        if (ready) net.home_since_ms = now;
        else if (now > net.home_since_ms + NET_HOME_WAIT_MS) {
            network_home_status_t h = network_time_home_status(now);
            printf("[WIFI] no home network for %lu s (state %d, %lu s): direct mode\n",
                   (unsigned long)((now - net.home_since_ms) / 1000u), (int)h.state, (unsigned long)h.seconds);
            net_direct(true, now);
        }   // (home_since may lie ahead at start)
    } else if (net.auto_direct && net_any() && now >= net.retry_ms) {
        if (wd_clients() == 0u) { puts("[WIFI] trying the home networks again"); net_home(settings.wifi_first, now); }
        else net.retry_ms = now + 60000u;              // a phone is on the clock's network: not now
    }
    if (now >= net.publish_ms) { net.publish_ms = now + 1000u; net_publish(); }
}
static void update_status_view(uint64_t now) {
    static uint64_t next_rssi_ms;
    view.wifi = UI_WIFI_NONE; view.status_text = NULL; view.quiet = quiet_active(&quiet);
    if (!radio_ok) return;
    if (net.direct) { view.wifi = UI_WIFI_DIRECT; return; }     // the clock's own network (0.10.0)
    if (net.off) return;                                           // Wi-Fi off (0.13.1): no icon
    network_home_status_t home = network_time_home_status(now);
    network_reference_status_t ref = network_time_reference_status(now);
    if (home.state == NETWORK_HOME_UNCONFIGURED) return;
    if (home.state == NETWORK_HOME_READY) {
        view.wifi = UI_WIFI_OK;
        if (now >= next_rssi_ms) {
            next_rssi_ms = now + 10000u;
            cyw43_arch_lwip_begin();
            if (cyw43_wifi_get_rssi(&cyw43_state, &rssi) != 0) rssi = -100;
            cyw43_arch_lwip_end();
        }
        view.wifi_level = rssi >= -60 ? 3 : rssi >= -70 ? 2 : rssi >= -80 ? 1 : 0;
    } else if (home.state == NETWORK_HOME_CONNECTING || home.state == NETWORK_HOME_ADDRESS) {
        view.wifi = now < 120000u ? UI_WIFI_CONNECTING : UI_WIFI_OFFLINE;   // after start-up: blinking
    } else view.wifi = UI_WIFI_OFFLINE;
    if (view.wifi == UI_WIFI_OFFLINE) view.status_text = T(T_NO_NETWORK);
    else if (now > 600000u && (!ref.synced || ref.sync_age > 86400u)) view.status_text = T(T_TIME_UNCHECKED);
}

// LEDs: the state for the signal dictionary (app/signals.c, host-tested).
static sig_flash_t flash_kind;
static uint64_t flash_ms, volume_led_until_ms, wifi_watch_until_ms;
static bool led_preview;                         // SETTINGS → LEDs → brightness is being changed
static uint64_t chime_wave_ms, half_glow_ms;     // quiet mode: chime / half hour shown as light (0.8.0)
static bool test_leds(uint64_t now, sig_rgb_t rgb[4], ui_text_t *what, unsigned *led);   // the LED check (0.8.4)
static void feedback(bool ok) { flash_kind = ok ? SIG_FLASH_OK : SIG_FLASH_ERROR; flash_ms = to_ms_since_boot(get_absolute_time()); }

// USB `led R G B` holds its colour until `led-off` (0.14.1): before, the signals redrew the LEDs within
// 50 ms, so the colour flashed too briefly to see (the 0.14.0 brightness check saw nothing).
static bool led_usb;
static sig_rgb_t led_usb_rgb;
static void demo_leds(uint64_t now, sig_state_t *st);   // the demo's light signal (0.14.8), after the Check code
static void leds_update(uint64_t now, int f) {
    static uint64_t next_led;
    if (iso_leds || now < next_led) return;
    next_led = now + 50u;
    sig_state_t st = {
        .now_ms = now,
        // quiet mode "nothing" also keeps the LEDs dark for that event
        .alarm_ringing = alarms.ringing >= 0 && quiet_light(qa(QE_ALARM)), .ring_started_ms = alarms.ring_started_ms,
        .finished_timer = quiet_light(qa(QE_TIMER)) ? f : -1, .finished_ms = f >= 0 ? timers[f].finished_ms : 0,
        .birthday = birthday_mask != 0 && quiet_light(qa(QE_BIRTHDAY)),
        .chime_wave = chime_wave_ms != 0, .chime_ms = chime_wave_ms, .half_glow = half_glow_ms != 0, .half_ms = half_glow_ms,
        .flash = flash_kind, .flash_ms = flash_ms,
        .volume_shown = now < volume_led_until_ms, .volume = settings.volume,
        .snoozed = g2_alarms_next_snooze(&alarms) >= 0, .missed = alarms.missed_mask != 0,
        .error = !sd_ok || !view.rtc_ok || view.rtc_osf,
    };
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) {
        st.timer_state[i] = timers[i].state;
        st.timer_left_ms[i] = timers[i].state == G2_TIMER_RUNNING && timers[i].deadline_ms > now ?
                              (uint32_t)(timers[i].deadline_ms - now) : 0;
    }
    if (radio_ok && now < wifi_watch_until_ms) {      // only after start-up or a new network, not forever
        network_home_status_t home = network_time_home_status(now);
        st.wifi_connecting = home.state == NETWORK_HOME_CONNECTING || home.state == NETWORK_HOME_ADDRESS;
    }
    demo_leds(now, &st);
    sig_rgb_t rgb[4];
    signals_compute(&st, rgb);
    if (led_preview) for (unsigned i = 0; i < 4; ++i) rgb[i] = (sig_rgb_t){255, 255, 255};   // menu: LED brightness
    { ui_text_t w; unsigned l; test_leds(now, rgb, &w, &l); }                          // the LED check
    if (led_usb) for (unsigned i = 0; i < 4; ++i) rgb[i] = led_usb_rgb;
    for (unsigned i = 0; i < 4; ++i) leds_set(i, rgb[i].r, rgb[i].g, rgb[i].b);
    leds_show();
}

static void timer_events_service(void);         // spoken timer events (0.13.8), before the signal starts
static void timers_service(uint64_t now) {
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i)
        if (g2_timer_service(&timers[i], now))
            printf("[TIMER] T%u finished (%lu s)\n", i + 1, (unsigned long)timers[i].started_s);
    timer_events_service();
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
                feedback(true);
                show_timers(T(T_HINT_SET));
            }
        } else if (e->key == KEY_MINUS) { if (timer_editor_back(&editor)) { screen = SCREEN_TIMERS; show_timers(T(T_HINT_CANCELLED)); } }
        else if (e->key == KEY_TIMER_MODE) { screen = SCREEN_TIMERS; show_timers(T(T_HINT_CANCELLED)); }
        return;
    }
    if (e->type == INPUT_TURN) {
        if (t->state != G2_TIMER_STOPPED) { feedback(false); show_timers(T(T_HINT_STOP_FIRST)); return; }
        unsigned step;
        uint32_t s = t->duration_s;
        for (int n = 0; n < (e->steps < 0 ? -e->steps : e->steps); ++n)
            s = timer_quick_adjust(&accel, s, e->steps > 0 ? 1 : -1, now, &step);
        if (s) g2_timer_set_duration(t, s);
        show_timers(NULL);
        return;
    }
    if (e->key == KEY_TIMER_ENC) {
        if (hold) { g2_timer_reset(t); show_timers(T(T_HINT_RESET)); printf("[TIMER] T%u reset\n", selected + 1); return; }
        bool was_stopped = t->state == G2_TIMER_STOPPED;
        if (g2_timer_toggle(t, now)) {
            if (was_stopped) save_timer_durations();
            printf("[TIMER] T%u %s\n", selected + 1, t->state == G2_TIMER_RUNNING ? (was_stopped ? "started" : "resumed") : "paused");
        }
        show_timers(NULL);
    } else if (e->key == KEY_TIMER_MODE) {
        if (hold) {
            if (t->state != G2_TIMER_STOPPED) { feedback(false); show_timers(T(T_HINT_STOP_FIRST)); return; }
            timer_editor_open(&editor, t->duration_s);
            screen = SCREEN_EDIT;
        } else { selected ^= 1u; show_timers(NULL); }
    }
}

// ---- Alarms and birthdays: sound, service, input ---------------------------------------------
// Scans PI2CLOCK/music/collections/<collection>/ for MP3 and WAV files (long names, any depth of one).
static void scan_music(void) {
    lib_clear(&lib);
    if (sd_ok) {
        static DIR d, sub;
        static FILINFO fi, f2;
        static char path[300];
        uint64_t t0 = time_us_64();
        if (f_opendir(&d, LIB_ROOT) == FR_OK) {
            while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
                if (!(fi.fattrib & AM_DIR) || fi.fname[0] == '.' || (fi.fattrib & (AM_HID | AM_SYS))) continue;
                int c = lib_add_collection(&lib, fi.fname);
                if (c < 0) break;
                snprintf(path, sizeof path, LIB_ROOT "/%s", fi.fname);
                if (f_opendir(&sub, path) != FR_OK) continue;
                while (f_readdir(&sub, &f2) == FR_OK && f2.fname[0])
                    if (!(f2.fattrib & (AM_DIR | AM_HID | AM_SYS)) && lib_is_audio(f2.fname)) lib_add_track(&lib, (unsigned)c, f2.fname);
                f_closedir(&sub);
            }
            f_closedir(&d);
        } else puts("[MUSIC] no folder " LIB_ROOT);
        lib_finish(&lib);
        printf("[MUSIC] %u collections, %u tracks in %lu ms%s\n", lib.ncoll, lib.ntrack, (unsigned long)((time_us_64() - t0) / 1000u),
               lib.truncated ? " (more on the card than fits: the rest is left out)" : "");
    } else puts("[MUSIC] no card");
}

// Plays a file of the card by its extension (MP3 or WAV).
static bool play_file(const char *path) {
    const char *dot = strrchr(path, '.');
    if (dot && (dot[1] == 'w' || dot[1] == 'W')) return player_wav(path);
    return player_mp3(path);
}
// `perf` details (0.13.6): the slowest track open, page command (with its text) and page data part.
static uint32_t perf_open_max_us, perf_cmd_max_us, perf_pub_max_us[3];
static char perf_cmd_slowest[40];

// Track by ID through a small cache (0.13.6): lib_find_id hashes every name of the library (up to 1500),
// and the settings data for the page asks once per alarm. A cached index counts only while that track
// still has the ID, so a changed card needs no invalidation.
static int track_of_id(uint32_t id) {
    static uint32_t ids[16];
    static int idx[16];
    static unsigned next;
    if (!id) return -1;
    for (unsigned k = 0; k < 16u; ++k)
        if (ids[k] == id && idx[k] >= 0 && (unsigned)idx[k] < lib.ntrack && lib_track_id(&lib, (unsigned)idx[k]) == id) return idx[k];
    int t = lib_find_id(&lib, id);
    if (t >= 0) { ids[next] = id; idx[next] = t; next = (next + 1u) % 16u; }
    return t;
}
static uint32_t random32(void) { return (uint32_t)time_us_64() * 2654435761u; }

// The library track + 1 (0 = signal) or the signal; a missing file falls back to the signal.
static void play_alarm_sound(unsigned choice) {
    static char path[300];
    if (choice && choice <= lib.ntrack && sd_ok) {
        lib_track_path(&lib, choice - 1u, path, sizeof path);
        route_next(BR_ALARM);
        if (play_file(path)) { player_route_bt(false); return; }
    }
    route_next(BR_ALARM);
    player_pattern(alarm_signal, COUNT_OF(alarm_signal), true, "alarm signal");
    player_route_bt(false);
}

static void music_interrupt(const char *why);
static bool vc_busy(void);                        // a voice command listens (0.15.0)
static void ring_begin(uint64_t now) {
    unsigned i = (unsigned)alarms.ringing;
    music_interrupt("alarm");                       // 0.9.7: the music goes on where it was afterwards
    const alarm_entry_t *a = &settings.alarms[i];
    if (!alarms.ring_from_snooze) {
        int t = track_of_id(settings.alarm_track_id[i]);
        if (a->sound == ALARM_SOUND_MUSIC) ring_choice[i] = (uint16_t)(t >= 0 ? t + 1 : 0);
        else if (a->sound == ALARM_SOUND_RANDOM && lib.ntrack) {
            unsigned pick = random32() % lib.ntrack;
            if (lib.ntrack > 1 && pick + 1u == random_previous[i]) pick = (pick + 1u) % lib.ntrack;
            ring_choice[i] = random_previous[i] = (uint16_t)(pick + 1u);
        } else ring_choice[i] = 0;
    }
    if (birthday_melody_playing) { birthday_melody_playing = false; birthday_melody_pending = true; }   // again later
    alarm_preview = false; alert_owner = false; ring_volume = -1;
    player_stop();
    apply_volume(now);
    play_alarm_sound(ring_choice[i]);
    printf("[ALARM] %u ringing %02u:%02u%s (%s), volume %u %%%s\n", i + 1, alarms.ring_hour, alarms.ring_minute,
           alarms.ring_from_snooze ? " after snooze" : "", alarm_sound_name(a->sound), settings.alarm_volume,
           settings.alarm_ramp ? " with fade-in" : "");
}

static const ds1302_datetime_t *trusted_local(void) { return view.rtc_ok && !view.rtc_osf ? &view.local : NULL; }

static void alarms_service(uint64_t now) {
    g2_alarm_event_t ev = g2_alarms_service(&alarms, settings.alarms, trusted_local(), now);
    if (ev == G2_ALARM_RING) ring_begin(now);
    else if (ev == G2_ALARM_MISSED) {
        player_stop();
        last_input_ms = now;          // an editor open under the alarm gets its full idle time again
        printf("[ALARM] %d not stopped within 5 min: missed\n", g2_alarms_first_missed(&alarms) + 1);
    }
    if (alarms.ringing >= 0 && player_active() && player_paused()) {   // a ringing alarm is never paused (0.9.2)
        player_resume(); puts("[ALARM] sound was paused: resumed");
    }
    if (alarms.ringing >= 0 && !player_active()) {          // the track ended or the speaker was lost
        play_alarm_sound(ring_choice[alarms.ringing]);
        printf("[ALARM] sound %s on the %s\n", player_active() ? "restarted" : "NOT restarted", player_on_bt() ? "speaker" : "clock");
    }
    if (alarm_preview && !player_active()) alarm_preview = false;

    const ds1302_datetime_t *local = trusted_local();
    static unsigned checked_minute = 0xFFFFu;      // birthdays: checked once per clock minute
    if (local && checked_minute != local->hour * 60u + local->minute) {
        checked_minute = local->hour * 60u + local->minute;
        uint16_t m = birthday_claim(settings.birthdays, local);   // once per year (last_year is saved)
        if (m) {
            birthday_mask |= m; birthday_since_ms = now; birthday_melody_pending = true;
            for (unsigned i = 0; i < CLOCK_BIRTHDAY_COUNT; ++i) if (m & (1u << i)) printf("[BIRTHDAY] %u today\n", i + 1);
            settings_save(&settings);
            for (unsigned i = 0; i < CLOCK_BIRTHDAY_COUNT; ++i)        // one greeting, for the first of them
                if (m & (1u << i)) {
                    uint16_t by = settings.birthdays[i].birth_year;
                    say_birthday(i, by && local->year > by ? (unsigned)(local->year - by) : 0u);
                    break;
                }
        }
    }
    if (birthday_mask && now >= birthday_since_ms && birthday_wait_expired(birthday_since_ms, now)) {
        puts("[BIRTHDAY] notice ended after 30 min");
        birthday_mask = 0; birthday_melody_pending = false;
        if (birthday_melody_playing) { player_stop(); birthday_melody_playing = false; }
    }
    if (birthday_melody_pending && !quiet_sound(qa(QE_BIRTHDAY))) birthday_melody_pending = false;   // quiet: no melody
    if (birthday_melody_pending && !audio_reserved() && finished_index() < 0 && !say_holds_alert()) {
        birthday_melody_pending = false;
        player_stop();
        apply_volume(now);
        route_next(BR_MUSIC);                    // the birthday melody goes where the music goes
        birthday_melody_playing = sd_ok && player_wav("PI2CLOCK/sounds/alerts/birthday.wav");
        if (!birthday_melody_playing) {
            route_next(BR_MUSIC);
            birthday_melody_playing = player_pattern(birthday_melody, COUNT_OF(birthday_melody), false, "birthday melody");
        }
        player_route_bt(false);
    }
    if (birthday_melody_playing && !player_active()) birthday_melody_playing = false;
}

static void preview_stop(void) {
    if (!alarm_preview) return;
    alarm_preview = false;
    player_stop();
}

static void preview_start(const alarm_entry_t *a, int track) {   // track: library index for MUSIC
    uint64_t now = to_ms_since_boot(get_absolute_time());
    player_stop();
    alarm_preview = true; preview_started_ms = now;
    apply_volume(now);
    unsigned choice = 0;
    if (a && a->sound == ALARM_SOUND_MUSIC && track >= 0) choice = (unsigned)track + 1u;
    else if (a && a->sound == ALARM_SOUND_RANDOM && lib.ntrack) choice = random32() % lib.ntrack + 1u;
    play_alarm_sound(choice);
}

static void open_alarms(const char *hint) {
    screen = SCREEN_ALARMS;
    alarm_hint = hint;
    screen_until_ms = to_ms_since_boot(get_absolute_time()) + TIMER_VIEW_MS;
}

static void ringing_input(const input_event_t *e) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    if (e->type == INPUT_TURN) {
        if (e->key == KEY_VOLUME_ENC && player_on_bt()) bt_volume_turn(e->steps);   // the alarm rings on the speaker
        else if (e->key == KEY_VOLUME_ENC) {
            int v = (ring_volume >= 0 ? ring_volume : (int)audio_out_get_volume()) + e->steps * 2;
            ring_volume = v < 0 ? 0 : v > 100 ? 100 : v;
        }
        return;
    }
    if (e->type != INPUT_PRESS) return;
    unsigned i = (unsigned)alarms.ringing;
    if (e->key == KEY_ALARM) {
        g2_alarms_stop(&alarms);
        player_stop();
        swallow_release = e->key;
        printf("[ALARM] %u stopped\n", i + 1);
    } else if (e->key == KEY_TIMER_MODE) {
        g2_alarms_snooze(&alarms, now, trusted_local());
        player_stop();
        swallow_release = e->key;
        printf("[ALARM] %u snoozed until %02u:%02u\n", i + 1, alarms.snooze[i].hour, alarms.snooze[i].minute);
        say_phrase("phrases/alarm.snoozed.wav", "alarm snoozed", true);   // "Будильник отложен на три минуты."
    }
}

static void save_alarm(unsigned i, const alarm_entry_t *a) {
    settings.alarms[i] = *a;
    g2_alarms_forget(&alarms, i);      // editing or disabling cancels its snooze and missed mark
    settings_save(&settings);
    char days[8];
    printf("[ALARM] %u %s %02u:%02u %s %s %u\n", i + 1, a->enabled ? "ON" : "off", a->hour, a->minute,
           g2_alarm_days_text(a->weekdays, days), alarm_sound_name(a->sound), a->track);
}

// Alarm list, editor and volume screen. Returns false for keys the caller handles.
static bool alarm_screen_input(const input_event_t *e) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    int steps = e->type == INPUT_TURN && e->key == KEY_TIMER_ENC ? e->steps : 0;
    bool rel = e->type == INPUT_RELEASE;
    screen_until_ms = now + TIMER_VIEW_MS;
    if (screen == SCREEN_ALARMS) {
        if (steps) {
            int n = (int)alarm_selected + steps, rows = (int)CLOCK_ALARM_COUNT + 1;
            alarm_selected = (unsigned)(((n % rows) + rows) % rows);
            alarm_hint = NULL;
            return true;
        }
        if (!rel) return e->type == INPUT_TURN;
        if (e->key == KEY_TIMER_ENC) {
            if (alarm_selected < CLOCK_ALARM_COUNT) {
                g2_alarm_editor_open(&alarm_editor, alarm_selected, &settings.alarms[alarm_selected]);
                int t = track_of_id(settings.alarm_track_id[alarm_selected]);
                alarm_editor.track_index = (uint16_t)(t >= 0 ? t : 0);
                alarm_hint = NULL;
                screen = SCREEN_ALARM_EDIT;
            } else {
                volume_draft = settings.alarm_volume; ramp_draft = settings.alarm_ramp;
                screen = SCREEN_ALARM_VOLUME;
                preview_start(NULL, -1);
            }
        } else if (e->key == KEY_SETTINGS) {
            // long press only (0.4.3): short touches switched alarms on by accident during the tests
            if (e->held_ms < INPUT_LONG_PRESS_MS) { alarm_hint = T(T_HINT_ONOFF); feedback(false); return true; }
            if (alarm_selected < CLOCK_ALARM_COUNT) {
                alarm_entry_t a = settings.alarms[alarm_selected];
                a.enabled = !a.enabled;
                save_alarm(alarm_selected, &a);
                alarm_hint = T(a.enabled ? T_HINT_SWITCHED_ON : T_HINT_SWITCHED_OFF);
            } else {
                settings.alarm_ramp = !settings.alarm_ramp;
                settings_save(&settings);
                alarm_hint = T(settings.alarm_ramp ? T_HINT_FADE_ON : T_HINT_FADE_OFF);
            }
        } else if (e->key == KEY_MINUS || e->key == KEY_ALARM) screen = SCREEN_HOME;
        else return e->key == KEY_TIMER_MODE ? false : true;
        return true;
    }
    if (screen == SCREEN_ALARM_EDIT) {
        g2_alarm_editor_t *ed = &alarm_editor;
        if (steps) {
            for (int n = 0; n < (steps < 0 ? -steps : steps); ++n) g2_alarm_editor_rotate(ed, steps, lib.ntrack);
            alarm_hint = NULL;
            if (alarm_preview) preview_start(&ed->draft, ed->track_index);   // hear the new choice
            return true;
        }
        if (!rel) return true;
        bool sound_field = ed->field == G2_AE_SOUND || ed->field == G2_AE_TRACK;
        if (e->key == KEY_TIMER_ENC) {
            preview_stop();
            g2_alarm_editor_result_t r = g2_alarm_editor_next(ed);
            alarm_hint = NULL;
            if (r == G2_AE_SAVE) {
                if (ed->draft.sound == ALARM_SOUND_MUSIC && ed->track_index < lib.ntrack)
                    settings.alarm_track_id[ed->slot] = lib_track_id(&lib, ed->track_index);   // saved with the alarm
                save_alarm(ed->slot, &ed->draft); feedback(true); open_alarms(T(T_HINT_SAVED));
            }
            else if (r == G2_AE_REFUSED) { alarm_hint = T(T_HINT_ONE_DAY); feedback(false); }
        } else if (e->key == KEY_SETTINGS && sound_field) {
            if (alarm_preview) preview_stop(); else preview_start(&ed->draft, ed->track_index);
        } else if (e->key == KEY_MINUS) {
            preview_stop();
            alarm_hint = NULL;
            if (g2_alarm_editor_back(ed) == G2_AE_CANCEL) open_alarms(T(T_HINT_CANCELLED));
        } else if (e->key == KEY_TIMER_MODE) { preview_stop(); open_alarms(T(T_HINT_CANCELLED)); }
        return true;
    }
    // SCREEN_ALARM_VOLUME: the signal plays at the edited volume (with the fade-in when on)
    if (steps) {
        int v = (int)volume_draft + steps * 2;
        volume_draft = (unsigned)(v < 0 ? 0 : v > 100 ? 100 : v);
        return true;
    }
    if (!rel) return true;
    if (e->key == KEY_SETTINGS) { ramp_draft = !ramp_draft; preview_start(NULL, -1); }
    else if (e->key == KEY_TIMER_ENC) {
        preview_stop();
        settings.alarm_volume = (uint8_t)volume_draft; settings.alarm_ramp = ramp_draft;
        settings_save(&settings);
        printf("[ALARM] volume %u %%, fade-in %s\n", volume_draft, ramp_draft ? "on" : "off");
        open_alarms(T(T_HINT_SAVED));
    } else if (e->key == KEY_MINUS || e->key == KEY_TIMER_MODE) { preview_stop(); open_alarms(T(T_HINT_CANCELLED)); }
    return true;
}

static void show_next_alarm(void) {
    char top[64], bottom[80];
    ds1302_datetime_t next;
    int z = g2_alarms_next_snooze(&alarms);
    const ds1302_datetime_t *local = trusted_local();
    int n = local ? alarm_next_occurrence(settings.alarms, local, &next) : -1;
    snprintf(top, sizeof top, "%s", T(T_NEXT_ALARM));
    if (z >= 0) snprintf(bottom, sizeof bottom, T(T_SNOOZED_LINE), z + 1, alarms.snooze[z].hour, alarms.snooze[z].minute);
    else if (n >= 0) snprintf(bottom, sizeof bottom, T(T_NEXT_LINE), i18n_weekday(next.weekday), next.day, next.month,
                              next.hour, next.minute, n + 1);
    else snprintf(bottom, sizeof bottom, "%s", T(local ? T_NONE_ENABLED : T_TIME_NOT_SET));
    ui_overlay(top, bottom, 3000);
    printf("[ALARM] next: %s\n", bottom);
}

// Clock screen texts: next alarm or snooze in the date line, missed alarm in the bottom line.
static void update_alarm_view(void) {
    static char alarm_text[32], notice[80];
    int z = g2_alarms_next_snooze(&alarms);
    view.alarm_snoozed = z >= 0;
    alarm_text[0] = 0;
    ds1302_datetime_t next;
    uint64_t a, b;
    const ds1302_datetime_t *local = trusted_local();
    // U+E000 bell (next alarm), U+E001 "zz" (snoozed): drawn icons in the OLED font
    if (z >= 0) snprintf(alarm_text, sizeof alarm_text, "\uE001 %02u:%02u", alarms.snooze[z].hour, alarms.snooze[z].minute);
    else if (local && alarm_next_occurrence(settings.alarms, local, &next) >= 0) {
        bool soon = clock_datetime_to_utc(local, &a) && clock_datetime_to_utc(&next, &b) && b - a < 86400u;
        if (soon) snprintf(alarm_text, sizeof alarm_text, "\uE000 %02u:%02u", next.hour, next.minute);
        else snprintf(alarm_text, sizeof alarm_text, "\uE000 %s %02u:%02u", i18n_weekday(next.weekday), next.hour, next.minute);
    }
    view.alarm_text = alarm_text;
    int m = g2_alarms_first_missed(&alarms);
    if (m >= 0) snprintf(notice, sizeof notice, T(T_MISSED_LINE), m + 1,
                         alarms.missed_hour[m], alarms.missed_minute[m]);
    view.notice = m >= 0 ? notice : NULL;
}

// ---- Music player (0.4, controls approved 2026-11-30, as G1 where possible) --------------------
// ALARM hold on the clock opens it; MODE returns to the clock while the music keeps playing; MODE,
// MINUS or ALARM hold stop it. Muting pauses it. The hourly chime and an alarm interrupt it and the
// music goes on afterwards from where it was, on the same output as before (0.9.7, as G1); music
// paused by hand stays paused and PLAY continues from the same place. A finished timer or the birthday
// melody still stop it: it stays paused and PLAY restarts the track (as G1 decided for timers).
static struct {
    bool on, paused, restart;
    int coll;                   // collection played, -1 = all music
    unsigned first;             // first library track of the play list
    lib_play_t play;            // order within the play list
    music_sleep_t sleep;
    unsigned track;             // library index of the current track
    uint32_t id;                // player_id() of our track
    char title[128];
} mp;
static struct {
    bool pending, play;         // a place to continue from; play it when the event ends (false: was paused)
    unsigned track;             // library index it belongs to
    player_mark_t mark;
    char why[8];
} mr;                           // music resume (0.9.7)
static unsigned coll_cursor;    // collection list: 0 = all music, 1.. = collections
static uint64_t coll_until_ms;

static bool music_play_current(void) {
    static char path[300];
    mp.track = mp.first + mp.play.pos;
    lib_track_path(&lib, mp.track, path, sizeof path);
    lib_track_title(&lib, mp.track, mp.title, sizeof mp.title);
    mp.paused = mp.restart = false;
    apply_volume(to_ms_since_boot(get_absolute_time()));
    if (mr.pending && mr.track == mp.track) player_start_at(&mr.mark);   // continue where it was interrupted
    if (mr.pending || mr.play)                   // 0.9.9 diagnosis: 0.9.8 resumed from the start on the speaker
        printf("[MUSIC-RESUME] start track %u: mark %s (pending %d, saved track %u, offset %lu, %lu s)\n", mp.track + 1u,
               mr.pending && mr.track == mp.track ? "used" : "NOT used", mr.pending, mr.track + 1u,
               (unsigned long)mr.mark.offset, (unsigned long)(mr.mark.frames / 44100u));
    mr.pending = mr.play = false;
    route_next(BR_MUSIC);
    uint64_t t0 = time_us_64();
    bool ok = play_file(path);
    player_route_bt(false);
    uint32_t us = (uint32_t)(time_us_64() - t0);   // directory search on the card + first buffer (0.13.6)
    if (us > perf_open_max_us) perf_open_max_us = us;
    printf("[MUSIC] track %u opened in %.0f ms\n", mp.track + 1u, us / 1000.0);
    if (ok) { mp.id = player_id(); return true; }
    mp.id = 0;
    mp.paused = true; mp.restart = true;
    return false;
}

// Play list = one collection or all music; unknown or empty collection: all music.
static void music_select(int coll) {
    unsigned count;
    lib_range(&lib, coll, &mp.first, &count);
    if (!count) { coll = -1; lib_range(&lib, -1, &mp.first, &count); }
    mp.coll = coll;
    mr.pending = mr.play = false;
    lib_play_init(&mp.play, count, (lib_mode_t)settings.music_mode, random32());
}

static void music_open(void) {
    if (mp.on) { screen = SCREEN_PLAYER; return; }
    if (!sd_ok || !lib.ntrack) { ui_overlay(T(T_MUSIC), T(T_NO_MUSIC), 2000); feedback(false); return; }
    music_select(settings.music_coll_id ? lib_find_coll_id(&lib, settings.music_coll_id) : -1);
    mp.sleep = (music_sleep_t){0};
    mp.on = true;
    screen = SCREEN_PLAYER;
    if (!audio_reserved()) music_play_current(); else { mp.paused = mp.restart = true; }
    printf("[MUSIC] open: %s, %u tracks, mode %u\n", mp.coll >= 0 ? lib_coll_name(&lib, (unsigned)mp.coll) : "all music",
           mp.play.count, (unsigned)mp.play.mode);
}

static bool music_playing_now(void) { return mp.on && mp.id && player_id() == mp.id; }

// The chime or an alarm takes the player: remember the place in the track (playing or paused by hand).
static void music_interrupt(const char *why) {
    if (!music_playing_now()) {
        if (mp.on && !mr.pending)                  // 0.9.8: why nothing is remembered (test of 0.9.7)
            printf("[MUSIC-RESUME] interrupt=%s: no music track playing (paused %d restart %d id %lu player %lu %s)\n", why,
                   mp.paused, mp.restart, (unsigned long)mp.id, (unsigned long)player_id(), player_source());
        return;
    }
    bool was_paused = player_paused();
    mr.pending = player_mark(&mr.mark);
    mr.play = mr.pending && !was_paused;
    mr.track = mp.track;
    snprintf(mr.why, sizeof mr.why, "%s", why);
    player_stop();
    mp.id = 0; mp.paused = mp.restart = true;
    printf("[MUSIC-RESUME] interrupt=%s track=%u at %lu s, %s\n", why, mp.track + 1u,
           (unsigned long)(mr.mark.frames / 44100u)   /* about: 44.1 kHz assumed */, mr.play ? "continues afterwards" : "stays paused");
}

static void music_close(void) {
    if (!mp.on) return;
    if (music_playing_now()) player_stop();
    mp.on = false;
    mr.pending = mr.play = false;
    if (screen == SCREEN_PLAYER || screen == SCREEN_COLLECTIONS) screen = SCREEN_HOME;
    puts("[MUSIC] closed");
}

static void music_toggle_pause(void) {
    if (!mp.on || audio_reserved()) return;
    if (mp.restart || !music_playing_now()) { music_play_current(); return; }   // also continues an interrupted track
    if (player_paused()) { player_resume(); mp.paused = false; } else { player_pause(); mp.paused = true; }
    printf("[MUSIC] %s\n", mp.paused ? "paused" : "playing");
}

static void music_step(int dir) {
    if (!mp.on || audio_reserved()) return;
    mr.pending = mr.play = false;                  // another track: nothing to continue
    if (dir > 0) lib_play_next(&mp.play, false); else lib_play_previous(&mp.play);
    music_play_current();
}

// Called every loop: next track at the end, interruption by alarms/timers/birthday, sleep timer.
static bool say_active(void);                 // speech plays (0.13.0)
static void music_service(uint64_t now) {
    if (!mp.on) return;
    if (screen == SCREEN_COLLECTIONS && now >= coll_until_ms) screen = SCREEN_PLAYER;
    if (music_sleep_expired(&mp.sleep, now)) { puts("[MUSIC] sleep timer: stop"); music_close(); return; }
    if (mr.play && !audio_reserved() && !alert_owner && finished_index() < 0 && !chime.on && !say_active() && !player_active() &&
        !vc_busy()) {
        printf("[MUSIC-RESUME] after %s: track %u continues\n", mr.why, mp.track + 1u);
        if (!music_play_current()) puts("[MUSIC-RESUME] track cannot be opened: paused");
        return;
    }
    if (mp.paused || mp.restart) return;
    if (music_playing_now()) return;
    if (audio_reserved() || alert_owner || finished_index() >= 0) {   // someone else took the output
        mp.paused = mp.restart = true;
        puts("[MUSIC] interrupted: paused, the track restarts on play");
        return;
    }
    player_mark_t lost;
    if (player_lost_mark(mp.id, &lost)) {              // the speaker went away: same track, from there (0.9.8)
        mr.pending = true; mr.play = false; mr.track = mp.track; mr.mark = lost;
        printf("[MUSIC-RESUME] speaker lost: track %u continues on the clock\n", mp.track + 1u);
        if (!music_play_current()) puts("[MUSIC-RESUME] track cannot be opened: paused");
        return;
    }
    lib_play_next(&mp.play, true);                     // the track ended
    if (!music_play_current()) puts("[MUSIC] track cannot be opened: paused");
}

// Collection list (0.7.0): 5-SETTINGS long in the player. Turn = choose, press or 5 = play it,
// 4-MINUS = back to the player, 3-MODE = clock. Only collections with tracks are listed.
static unsigned coll_rows(int map[LIB_MAX_COLLECTIONS + 1]) {
    unsigned n = 0;
    map[n++] = -1;
    for (unsigned c = 0; c < lib.ncoll; ++c) if (lib.coll[c].count) map[n++] = (int)c;
    return n;
}
static void collections_open(void) {
    int map[LIB_MAX_COLLECTIONS + 1];
    unsigned n = coll_rows(map);
    coll_cursor = 0;
    for (unsigned i = 0; i < n; ++i) if (map[i] == mp.coll) coll_cursor = i;
    screen = SCREEN_COLLECTIONS;
    coll_until_ms = to_ms_since_boot(get_absolute_time()) + 30000u;
}
static void collections_input(const input_event_t *e) {
    int map[LIB_MAX_COLLECTIONS + 1];
    unsigned n = coll_rows(map);
    coll_until_ms = to_ms_since_boot(get_absolute_time()) + 30000u;
    if (e->type == INPUT_TURN) {
        if (e->key == KEY_TIMER_ENC) coll_cursor = (unsigned)(((int)coll_cursor + e->steps % (int)n + (int)n) % (int)n);
        return;
    }
    if (e->type != INPUT_RELEASE) return;
    if (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS) {
        int c = map[coll_cursor < n ? coll_cursor : 0];
        settings.music_coll_id = c >= 0 ? lib_coll_id(&lib, (unsigned)c) : 0;
        settings_save(&settings);
        music_select(c);
        screen = SCREEN_PLAYER;
        if (!audio_reserved()) music_play_current();
        printf("[MUSIC] collection %s, %u tracks\n", c >= 0 ? lib_coll_name(&lib, (unsigned)c) : "all music", mp.play.count);
    } else if (e->key == KEY_MINUS) screen = SCREEN_PLAYER;
    else if (e->key == KEY_MODE) screen = SCREEN_HOME;
}
static void collections_draw(void) {
    int map[LIB_MAX_COLLECTIONS + 1];
    unsigned n = coll_rows(map), w0 = coll_cursor > 3u ? coll_cursor - 3u : 0u;
    static char counts[4][12];
    ui_menu_t m;
    memset(&m, 0, sizeof m);
    m.title = T(T_COLLECTIONS);
    m.hint = T(T_HINT_BACK);
    m.selectable = true;
    for (unsigned r = 0; r < 4 && w0 + r < n; ++r) {
        int c = map[w0 + r];
        snprintf(counts[r], sizeof counts[r], "%u", c >= 0 ? lib.coll[c].count : lib.ntrack);
        m.rows[r] = (ui_menu_row_t){c >= 0 ? lib_coll_name(&lib, (unsigned)c) : T(T_ALL_MUSIC), counts[r]};
        m.count = r + 1;
    }
    m.selected = coll_cursor - w0;
    ui_menu(&m);
}

static void player_input(const input_event_t *e, bool hold) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    if (e->type == INPUT_TURN) { if (e->key == KEY_TIMER_ENC) music_step(e->steps > 0 ? 1 : -1); return; }
    switch (e->key) {
    case KEY_TIMER_ENC: if (!hold) music_toggle_pause(); break;
    case KEY_SETTINGS: if (hold) collections_open(); else music_step(1); break;   // long: collections (0.7.0)
    case KEY_MINUS: if (hold) music_close(); else music_step(-1); break;
    case KEY_ALARM:
        if (hold) music_close();
        else {
            lib_play_cycle_mode(&mp.play);
            settings.music_mode = (uint8_t)mp.play.mode;
            settings_save(&settings);
            printf("[MUSIC] mode %u\n", (unsigned)mp.play.mode);
        }
        break;
    case KEY_MODE: if (hold) music_close(); else screen = SCREEN_HOME; break;
    case KEY_TIMER_MODE:
        if (hold) {                                      // start / reset the selected timer, music keeps playing
            g2_timer_t *t = &timers[selected];
            if (t->state == G2_TIMER_STOPPED) {
                g2_timer_start(t, now); feedback(true);
                printf("[TIMER] T%u started from the player\n", selected + 1);
            } else { g2_timer_reset(t); printf("[TIMER] T%u reset from the player\n", selected + 1); }
        } else printf("[MUSIC] sleep %u min\n", music_sleep_cycle(&mp.sleep, now));
        break;
    default: break;
    }
}


// ---- Hourly chime and half-hour signal (0.6.0, scheme approved 2026-12-01) --------------------
#define CHIME_DIR "PI2CLOCK/sounds/chimes/"
static int chime_last_slot = -1;
static const player_note_t beep_double[] = {{2730, 60}, {0, 70}, {2730, 60}};   // as on Montana watches
static const player_note_t beep_single[] = {{2730, 70}};

static chime_cfg_t chime_config(void) {
    const ds1302_datetime_t *t = trusted_local();
    chime_cfg_t c = {settings.chime_mode, settings.chime_melody != 0, settings.chime_half != 0, settings.quiet_on != 0,
                     settings.quiet_start, settings.quiet_end, settings.quiet_off_start, settings.quiet_off_end,
                     settings.quiet_off_days, t ? t->weekday : 0u};
    return c;
}

static void chime_stop(void) {
    if (chime.on && player_active() && !strcmp(player_source(), chime.source)) player_stop();
    chime.on = chime.preview = false;
}

static bool chime_file_exists(const char *file) {
    char path[48];
    snprintf(path, sizeof path, CHIME_DIR "%s", file);
    return sd_ok && card_exists(path);
}

static void chime_add(chime_act_kind_t k, unsigned count, const char *file) {
    if (chime.n >= CHIME_MAX_STEPS) return;
    chime_action_t *a = &chime.act[chime.n++];
    a->kind = k; a->count = (uint8_t)count;
    snprintf(a->file, sizeof a->file, "%s", file ? file : "");
}

// Steps -> actions (which files exist on the card).
static void chime_resolve(const chime_step_t *steps, unsigned n) {
    chime.n = 0;
    char f[16];
    for (unsigned k = 0; k < n; ++k) {
        switch (steps[k].kind) {
        case STEP_MELODY: if (chime_file_exists("strike00.wav")) chime_add(ACT_WAV, 1, "strike00.wav"); break;
        case STEP_STRIKES:
            snprintf(f, sizeof f, "strike%02u.wav", steps[k].count);
            if (chime_file_exists(f)) chime_add(ACT_WAV, 1, f);
            // no file with N strikes: strike01.wav N times (user 2026-12-01: strike01 is one strike)
            else if (chime_file_exists("strike01.wav")) for (unsigned j = 0; j < steps[k].count; ++j) chime_add(ACT_WAV, 1, "strike01.wav");
            else chime_add(ACT_BELL, steps[k].count, NULL);        // no file: built-in bell
            break;
        case STEP_STRIKE1:
            if (chime_file_exists("strike01.wav")) chime_add(ACT_WAV, 1, "strike01.wav"); else chime_add(ACT_BELL, 1, NULL);
            break;
        case STEP_BEEP2: chime_add(ACT_BEEP2, 1, NULL); break;
        case STEP_HALF: if (chime_file_exists("half.wav")) chime_add(ACT_WAV, 1, "half.wav"); else chime_add(ACT_BEEP1, 1, NULL); break;
        }
    }
}

// Gapless chain: the next action, if it is a WAV file, continues the current one.
static bool chime_chain(char *path, unsigned size) {
    if (!chime.on || chime.i >= chime.n || chime.act[chime.i].kind != ACT_WAV) return false;
    snprintf(path, size, CHIME_DIR "%s", chime.act[chime.i++].file);
    return true;
}

static bool chime_action(const chime_action_t *a) {
    char path[48];
    switch (a->kind) {
    case ACT_WAV:
        snprintf(path, sizeof path, CHIME_DIR "%s", a->file);
        return player_wav_chain(path, chime_chain);       // chain before the first read (0.13.2)
    case ACT_BELL: return player_bell(a->count, 2500);
    case ACT_BEEP2: return player_pattern(beep_double, COUNT_OF(beep_double), false, "beep x2");
    case ACT_BEEP1: return player_pattern(beep_single, COUNT_OF(beep_single), false, "beep x1");
    }
    return false;
}

static void chime_next(void) {
    // The volume is applied to the samples when they are queued: set it before the first blocks
    // (0.6.0 queued about 0.14 s - the attack of the first strike - at the music volume).
    audio_out_volume(menu_vol_draft >= 0 ? (unsigned)menu_vol_draft :
                     chime_volume_draft >= 0 ? (unsigned)chime_volume_draft : settings.chime_volume);
    while (chime.i < chime.n) {
        route_next(BR_CHIME);
        bool ok = chime_action(&chime.act[chime.i++]);
        player_route_bt(false);
        if (ok) { snprintf(chime.source, sizeof chime.source, "%s", player_source()); return; }
    }
    chime.on = chime.preview = false;
}

static void chime_play(const chime_step_t *steps, unsigned n, bool preview) {
    chime_stop();
    if (!n || player_active()) return;
    chime_resolve(steps, n);
    chime.i = 0; chime.on = true; chime.preview = preview;
    chime_next();
}

static void chime_start(chime_kind_t kind, uint8_t hour, bool preview) {
    chime_cfg_t c = chime_config();
    if (c.mode == CHIME_VOICE) c.mode = CHIME_STRIKES;   // the voice could not speak: strikes instead (0.14.0)
    chime_step_t st[CHIME_MAX_STEPS];
    unsigned n = chime_plan(&c, kind, hour, st);
    printf("[CHIME] %s %s%u\n", preview ? "test" : "due", kind == CHIME_HALF ? "half past " : "hour ", hour);
    chime_play(st, n, preview);
}

static bool chime_say(uint8_t hour, bool preview);   // the hour spoken (0.14.0), after the speech code
static void chime_service(uint64_t now) {
    if (chime_wave_ms && now - chime_wave_ms > SIG_WAVE_MS) chime_wave_ms = 0;
    if (half_glow_ms && now - half_glow_ms > SIG_GLOW_MS) half_glow_ms = 0;
    if (chime.on) {
        if (audio_reserved() || alert_owner) { chime.on = chime.preview = false; return; }   // they own the player now
        if (player_active()) {
            if (strcmp(player_source(), chime.source)) chime.on = chime.preview = false;      // music, a test file...
            return;
        }
        chime_next();
        return;
    }
    const ds1302_datetime_t *t = trusted_local();
    if (!t) return;
    chime_cfg_t c = chime_config();
    quiet_schedule(&quiet, chime_quiet(&c, t->hour * 60u + t->minute));   // quiet hours switch quiet mode on
    c.quiet_on = false;                       // quiet mode decides below (0.8.0), not chime_due()
    chime_kind_t k = chime_due(&c, t->hour, t->minute, &chime_last_slot);
    if (k == CHIME_NONE) return;
    quiet_action_t a = qa(k == CHIME_HOUR ? QE_CHIME : QE_HALF);
    if (!quiet_sound(a)) {
        if (quiet_light(a)) { if (k == CHIME_HOUR) chime_wave_ms = now; else half_glow_ms = now; }
        printf("[CHIME] quiet mode: %s\n", quiet_light(a) ? "light only" : "nothing");
        return;
    }
    // never over an alarm or a timer signal; music (playing or paused) is interrupted and goes on (0.9.7)
    if (audio_reserved() || alert_owner) { puts("[CHIME] skipped (audio busy)"); return; }
    music_interrupt("chime");
    if (player_active()) { puts("[CHIME] skipped (audio busy)"); return; }
    if (k == CHIME_HOUR && c.mode == CHIME_VOICE) {
        if (chime_say(t->hour, false)) return;
        puts("[CHIME] the voice could not speak: strikes instead");
    }
    chime_start(k, t->hour, false);
}

// Menu preview of a signal setting (plays even in quiet mode: it is what the user asked to hear).
static void preview_start(const alarm_entry_t *a, int track);
static void preview_stop(void);
static void chime_preview(menu_item_t it, int v) {
    chime_step_t st = {STEP_BEEP2, 1};
    if (it == MI_ALARM_VOLUME || it == MI_ALARM_RAMP) {   // 1.2.0: the alarm sound at the volume / fade-in being set
        if (audio_reserved() && !alarm_preview) return;
        if (!alarm_preview || it == MI_ALARM_RAMP || !player_active()) preview_start(NULL, -1);
        return;
    }
    if (it == MI_VOLUME) {                              // a beep at the new volume; music is heard as it is
        if (audio_reserved() || alert_owner || music_playing_now() || mp.on || player_active()) return;
        chime_play(&st, 1, true);
        return;
    }
    bool voice = it == MI_CHIME ? v == 3 : it == MI_CHIME_VOLUME && settings.chime_mode == CHIME_VOICE;
    if (it == MI_CHIME) {
        if (!v) { chime_stop(); return; }
        st = v == 1 ? (chime_step_t){STEP_STRIKE1, 1} : (chime_step_t){STEP_BEEP2, 1};
    } else if (it == MI_CHIME_MELODY) {
        if (!v) { chime_stop(); return; }
        st = (chime_step_t){STEP_MELODY, 1};
    } else if (it == MI_HALF) {
        if (!v) { chime_stop(); return; }
        st = (chime_step_t){STEP_HALF, 1};
    } else if (it != MI_CHIME_VOLUME) return;
    if (audio_reserved() || alert_owner) return;
    if (music_playing_now() || mp.on) return;         // never stop the music for a preview
    if (voice) {                                      // the current hour, as it will be spoken
        const ds1302_datetime_t *t = trusted_local();
        chime_stop();
        if (!player_active() && chime_say(t ? t->hour : 12u, true)) return;
    }
    chime_play(&st, 1, true);
}

// ---- Spoken information (0.13.0, "Сказать" as in G1) ------------------------------------------
// The time, the date, the next alarm and the timers, assembled by app/speech.c from the tokens of a
// voice pack (Russian or, 1.1.0, German) and played as one gapless WAV chain (like the chime strikes). The first pack found
// is used: recorded voices first, then the synthesised test voice test_01. Every file is checked before
// the start; a missing one gives a notice on the screen and a log line, never another sound. Speech
// goes where the music goes, interrupts the music, which then continues (as after the chime), and never
// sounds over an alarm, a timer signal or the birthday melody.
// 1.1.0: the voice follows the clock language - German menus look in voices/de-DE/ first; without a German
// pack (and for English, which has no voice yet) the Russian pack speaks, with Russian grammar.
#define VOICE_ROOT "PI2CLOCK/voices/"
static const char *const voice_langs[] = {"ru-RU", "de-DE"};
static const char *const voice_ids[] = {"male_01", "female_01", "male_02", "female_02", "male_03", "female_03", "test_01"};
static struct {
    bool on;
    unsigned i;
    uint32_t id;                   // player_id() of the speech (the chain keeps it)
    bool before_alert;             // a timer's finish: its signal waits until this ends (0.13.8)
    char base[48];
    speech_plan_t plan;
} say;

// The pack found is kept for a minute (0.13.3): searching up to seven folders on the card took ~0.2 s.
static uint64_t say_found_ms;
static uint8_t say_found_for = 0xFFu;            // the clock language the pack was looked for
static bool say_find_voice(void) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    unsigned want = settings.ui_lang == LANG_DE ? 1u : 0u;
    if (say.base[0] && say_found_ms && now - say_found_ms < 60000u && say_found_for == want) return true;
    char path[96];
    for (unsigned pass = 0; pass < 2u; ++pass) {
        unsigned l = pass ? 0u : want;
        if (pass && !want) break;
        for (unsigned k = 0; k < COUNT_OF(voice_ids); ++k) {
            snprintf(path, sizeof path, VOICE_ROOT "%s/%s/tokens/num/000.wav", voice_langs[l], voice_ids[k]);
            if (card_exists(path)) {
                snprintf(say.base, sizeof say.base, VOICE_ROOT "%s/%s/", voice_langs[l], voice_ids[k]);
                speech_set_lang(l ? SPEECH_LANG_DE : SPEECH_LANG_RU);
                say_found_ms = now; say_found_for = (uint8_t)want;
                return true;
            }
        }
    }
    say.base[0] = 0;
    return false;
}

static void say_sync(void) { if (sd_ok) (void)say_find_voice(); }

// Is a file of the voice pack on the card (0.13.10, whole recordings)? Answers are kept per pack (64 paths),
// and the player is served between card lookups, so music on the clock does not run dry while a phrase
// is put together.
static uint32_t say_has_key[64];
static void say_has_forget(void) { memset(say_has_key, 0, sizeof say_has_key); }
static bool say_has(const char *path) {
    uint32_t *key = say_has_key;
    static bool yes[64];
    static unsigned next;
    static char base[48];
    if (!sd_ok || !say_find_voice()) return false;
    if (strcmp(base, say.base)) { say_has_forget(); snprintf(base, sizeof base, "%s", say.base); }
    uint32_t h = 2166136261u;
    for (const char *c = path; *c; ++c) { h ^= (uint8_t)*c; h *= 16777619u; }
    if (!h) h = 1;
    for (unsigned k = 0; k < 64u; ++k) if (key[k] == h) return yes[k];
    player_service();
    char full[96];
    snprintf(full, sizeof full, "%s%s", say.base, path);
    bool found = card_exists(full);
    key[next] = h; yes[next] = found; next = (next + 1u) % 64u;
    return found;
}

static bool say_chain(char *path, unsigned size) {
    if (!say.on || say.i >= say.plan.n) return false;
    snprintf(path, size, "%s%s", say.base, say.plan.part[say.i++]);
    return true;
}

static bool say_active(void) { return say.on; }
static bool say_holds_alert(void) { return say.on && say.before_alert; }
static bool say_busy(void) { return audio_reserved() || alert_owner || finished_index() >= 0; }

// How a message is played (0.13.8): asked for (notices on the screen, music route), an event (silent when
// it cannot, the route of its event), or the finish of a timer (before the signal, which waits for it; the
// music is stopped as by the signal and does not come back).
typedef enum { SAY_ASKED, SAY_EVENT, SAY_BEFORE_ALERT } say_kind_t;
#define SAY_ROUTE_CLOCK 0xFFu                    // confirmations: always the clock's own speaker (0.13.9)
static bool say_play_as(const speech_plan_t *plan, const char *what, say_kind_t kind, unsigned route);
static bool say_play(const speech_plan_t *plan, const char *what) { return say_play_as(plan, what, SAY_ASKED, BR_MUSIC); }
static bool say_play_as(const speech_plan_t *plan, const char *what, say_kind_t kind, unsigned route) {
    bool asked = kind == SAY_ASKED;
    int vol = say_next_vol; say_next_vol = -1;   // for this speech only
    bool busy = kind == SAY_BEFORE_ALERT ? audio_reserved() || alert_owner : say_busy();
    if (busy) { if (asked) ui_overlay(T(T_SAY_BUSY), "", 1500); printf("[SPEECH] %s: audio busy\n", what); return false; }
    if (!sd_ok || !say_find_voice()) {
        if (asked) ui_overlay(T(T_SAY_NO_VOICE), VOICE_ROOT, 3000);
        printf("[SPEECH] %s: no voice pack in " VOICE_ROOT "\n", what);
        return false;
    }
    // The sound stops first, then the files are checked (0.13.3): the checks hold the main loop for a
    // moment, which music running on would hear as a click. Without a file the music continues by itself.
    if (chime.on) chime_stop();
    if (say.on && player_id() == say.id) player_stop();
    say.on = false;
    if (kind != SAY_BEFORE_ALERT) music_interrupt("speech");   // the signal does not bring music back
    if (player_active()) player_stop();          // a test tone or a click: the request wins
    char path[96];
    for (unsigned k = 0; k < plan->n; ++k) {
        snprintf(path, sizeof path, "%s%s", say.base, plan->part[k]);
        if (!card_exists(path)) {
            if (asked) ui_overlay(T(T_SAY_NO_FILE), plan->part[k], 3000);
            printf("[SPEECH] %s: missing %s\n", what, path);
            say_found_ms = 0;                    // look for the pack again next time
            say_has_forget();
            return false;
        }
    }
    say.plan = *plan;
    say.i = 1;
    snprintf(path, sizeof path, "%s%s", say.base, plan->part[0]);
    say_vol = vol;
    audio_out_volume(say_vol >= 0 ? (unsigned)say_vol : settings.volume);   // applied as the samples are queued: set before the start
    if (route != SAY_ROUTE_CLOCK) route_next(route);
    say.on = true;                               // say_chain answers only while on
    say.before_alert = kind == SAY_BEFORE_ALERT;
    bool ok = player_wav_chain(path, say_chain); // chain before the first read: short first words (0.13.2)
    player_route_bt(false);
    if (!ok) { say.on = false; printf("[SPEECH] %s: cannot open %s\n", what, path); return false; }
    say.id = player_id();
    printf("[SPEECH] %s: %u files from %s%s\n", what, plan->n, say.base, player_on_bt() ? " (speaker)" : "");
    return true;
}

static void say_service(void) {
    if (!say.on) return;
    if (!player_active() || player_id() != say.id) { say.on = false; puts("[SPEECH] done"); }
}

// Timer events (0.13.8, user: every action is spoken, the finish before the signal). Seen as state changes,
// so keys, the page and USB are covered alike. Voice messages "Все" speak every action, "Важные" only the
// finish; quiet mode keeps only the finish, and only when the timer signal itself may sound.
static void timer_events_service(void) {
    static bool init;
    static g2_timer_state_t last[G2_TIMER_COUNT];
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) {
        g2_timer_state_t st = timers[i].state, was = init ? last[i] : st;
        last[i] = st;
        if (st == was) continue;
        int ev = st == G2_TIMER_FINISHED ? SPEECH_EVENT_FINISHED :
                 st == G2_TIMER_PAUSED && was == G2_TIMER_RUNNING ? SPEECH_EVENT_PAUSED :
                 st == G2_TIMER_RUNNING && was == G2_TIMER_PAUSED ? SPEECH_EVENT_RESUMED :
                 st == G2_TIMER_RUNNING && was == G2_TIMER_STOPPED ? SPEECH_EVENT_STARTED :
                 st == G2_TIMER_STOPPED && (was == G2_TIMER_RUNNING || was == G2_TIMER_PAUSED) ? SPEECH_EVENT_CANCELLED : -1;
        if (ev < 0) continue;                       // FINISHED -> STOPPED: the signal was acknowledged
        bool finish = ev == SPEECH_EVENT_FINISHED;
        if (settings.voice_msgs < (finish ? 1u : 2u)) continue;
        if (finish ? !quiet_sound(qa(QE_TIMER)) : quiet_active(&quiet)) continue;
        speech_plan_t p; speech_clear(&p);
        speech_timer_event(&p, i, (speech_timer_event_t)ev, timers[i].started_s ? timers[i].started_s : timers[i].duration_s,
                           g2_timer_remaining_s(&timers[i], to_ms_since_boot(get_absolute_time())));
        static const char *const names[] = {"timer started", "timer paused", "timer resumed", "timer cancelled", "timer finished"};
        say_play_as(&p, names[ev], finish ? SAY_BEFORE_ALERT : SAY_EVENT, BR_TIMER);
    }
    init = true;
}

// Confirmations of actions and states (0.13.9, user): only with voice messages "Все". What the user did
// (quiet mode, snooze) is always confirmed; what happened by itself (speaker, Wi-Fi) is not spoken in quiet
// mode. They play on the clock's own speaker, music comes back after them.
static void say_phrase(const char *path, const char *what, bool by_user) {
    if (settings.voice_msgs < 2u) { printf("[SPEECH] %s: not spoken (voice messages: %s)\n", what, settings.voice_msgs ? "important" : "off"); return; }
    if (!by_user && quiet_active(&quiet)) { printf("[SPEECH] %s: not spoken (quiet mode)\n", what); return; }
    speech_plan_t p; speech_clear(&p); speech_add(&p, path);
    say_play_as(&p, what, SAY_EVENT, SAY_ROUTE_CLOCK);
}
// "С днём рождения! Исполняется …" before the birthday melody, which waits for it (voice messages "Важные"
// or "Все", and only when the melody itself may sound).
static void say_birthday(unsigned index, unsigned age) {
    if (settings.voice_msgs < 1u || !quiet_sound(qa(QE_BIRTHDAY))) return;
    speech_plan_t p; speech_clear(&p); speech_birthday(&p, age);
    char what[24]; snprintf(what, sizeof what, "birthday %u", index + 1u);
    say_play_as(&p, what, SAY_BEFORE_ALERT, BR_MUSIC);
}

// The hour spoken by the chime (0.14.0, user: "Семнадцать часов ровно" on the hour): the chime's route and
// volume; quiet mode was already decided by the chime. False when it cannot (no voice, a missing file).
static bool chime_say(uint8_t hour, bool preview) {
    speech_plan_t p; speech_clear(&p); speech_time(&p, hour, 0);
    say_next_vol = chime_volume_draft >= 0 ? chime_volume_draft : settings.chime_volume;
    printf("[CHIME] %s hour %u: voice\n", preview ? "test" : "due", hour);
    return say_play_as(&p, preview ? "hour (test)" : "hour", SAY_EVENT, BR_CHIME);
}

static bool say_time(void) {
    const ds1302_datetime_t *t = trusted_local();
    if (!t) { ui_overlay(T(T_TIME_NOT_SET), "", 2000); puts("[SPEECH] time: not set"); return false; }
    char hm[8];
    snprintf(hm, sizeof hm, "%02u:%02u", t->hour, t->minute);
    ui_overlay(T(T_SAY_TIME), hm, 2500);
    speech_plan_t p; speech_clear(&p); speech_time(&p, t->hour, t->minute);
    return say_play(&p, "time");
}

static bool say_date(void) {
    const ds1302_datetime_t *t = trusted_local();
    if (!t) { ui_overlay(T(T_TIME_NOT_SET), "", 2000); puts("[SPEECH] date: not set"); return false; }
    char d[16];
    snprintf(d, sizeof d, "%02u.%02u.%04u", t->day, t->month, t->year);
    ui_overlay(i18n_weekday_full(t->weekday), d, 2500);
    speech_plan_t p; speech_clear(&p); speech_date(&p, t->weekday, t->day, t->month, t->year);
    return say_play(&p, "date");
}

// Whole days from the local date to the date of `when` (0 today, 1 tomorrow, ...).
static unsigned days_until(const ds1302_datetime_t *local, const ds1302_datetime_t *when) {
    ds1302_datetime_t a = *local, b = *when;
    a.hour = a.minute = a.second = b.hour = b.minute = b.second = 0;
    uint64_t ua, ub;
    if (!clock_datetime_to_utc(&a, &ua) || !clock_datetime_to_utc(&b, &ub) || ub < ua) return 0;
    return (unsigned)((ub - ua) / 86400u);
}

static bool next_alarm_plan(speech_plan_t *pp) {
    const ds1302_datetime_t *local = trusted_local();
    if (!local) return false;
    speech_plan_t p; speech_clear(&p);
    int z = g2_alarms_next_snooze(&alarms);
    ds1302_datetime_t next;
    if (z >= 0) {
        unsigned h = alarms.snooze[z].hour, m = alarms.snooze[z].minute;
        bool tomorrow = h * 60u + m < local->hour * 60u + local->minute;
        speech_next_alarm(&p, true, tomorrow ? SPEECH_DAY_TOMORROW : SPEECH_DAY_TODAY, 0, h, m);
    } else if (alarm_next_occurrence(settings.alarms, local, &next) >= 0) {
        unsigned d = days_until(local, &next);
        speech_next_alarm(&p, true, d == 0 ? SPEECH_DAY_TODAY : d == 1 ? SPEECH_DAY_TOMORROW : SPEECH_DAY_WEEKDAY,
                          next.weekday, next.hour, next.minute);
    } else speech_next_alarm(&p, false, SPEECH_DAY_TODAY, 0, 0, 0);
    *pp = p;
    return true;
}
static bool say_next_alarm(void) {
    show_next_alarm();                           // the same answer on the screen
    speech_plan_t p;
    return next_alarm_plan(&p) && say_play(&p, "next alarm");
}

static bool any_timer_active(void) {
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i)
        if (timers[i].state == G2_TIMER_RUNNING || timers[i].state == G2_TIMER_PAUSED) return true;
    return false;
}

// The running and paused timers; with none, both say "не запущен".
static bool say_timers(void) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    bool any = any_timer_active();
    speech_plan_t p; speech_clear(&p);
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) {
        g2_timer_state_t st = timers[i].state;
        bool active = st == G2_TIMER_RUNNING || st == G2_TIMER_PAUSED;
        if (any && !active) continue;
        speech_timer(&p, i, !active ? SPEECH_TIMER_IDLE : st == G2_TIMER_PAUSED ? SPEECH_TIMER_PAUSED : SPEECH_TIMER_RUNNING,
                     active ? g2_timer_remaining_s(&timers[i], now) : 0);
    }
    show_timers(NULL);
    return say_play(&p, "timers");
}

// ---- Check (0.8.4): hardware tests for assembly and service, SETTINGS → Проверка ------------------
// Every test runs until 4-MINUS is held (so the key test can show a short 4); the clock keeps running.
typedef enum { TEST_DISPLAY, TEST_KEYS, TEST_LEDS, TEST_SOUND, TEST_CARD, TEST_SENSORS, TEST_VOICE, TEST_MIC, TEST_VCMD } test_kind_t;
static void vcmd_screen_start(void);              // SETTINGS → Голосовые команды runs as a Check page (0.15.0)
static void vcmd_screen_input(const input_event_t *e);
static void vcmd_screen_stop(void);
static void vcmd_screen_draw(void);
static struct {
    test_kind_t kind;
    unsigned step;
    uint64_t start_ms;
    int enc[2]; unsigned enc_press[2];
    char key_text[48];
    char card[7][24];
} test;
static bool led_test;                           // the LED test drives the LEDs itself

static const char *key_label(input_key_t k) {
    switch (k) {
    case KEY_TIMER_MODE: return "1 TimerMode";
    case KEY_ALARM: return "2 Alarm";
    case KEY_MODE: return "3 Mode";
    case KEY_MINUS: return "4 Minus";
    case KEY_SETTINGS: return "5 Settings";
    case KEY_TIMER_ENC: return T(T_K_TIMER_ENC);
    case KEY_VOLUME_ENC: return T(T_K_VOLUME_ENC);
    default: return "?";
    }
}

// Frequency sweep (0.9.7, user): 50 Hz - 12 kHz, one second each, the frequency on the screen.
static const unsigned sweep_hz[] = {50u, 100u, 200u, 440u, 1000u, 2000u, 3000u, 5000u, 8000u, 10000u, 12000u};
static unsigned sweep_i;
static uint64_t sweep_next_ms;
static void sweep_play(uint64_t now) {
    player_tone(sweep_hz[sweep_i], 44100u);
    printf("[TEST] sweep %u Hz\n", sweep_hz[sweep_i]);
    sweep_next_ms = now + 1000u;
}
static void test_sound_step(void) {
    static const unsigned tones[] = {440u, 1000u};
    audio_out_volume(settings.volume);
    if (test.step < 2) player_tone(tones[test.step], 44100u);
    else if (test.step == 2) { sweep_i = 0; sweep_play(to_ms_since_boot(get_absolute_time())); }   // test_service goes on
    else player_bell(3, 2500);
}

static void test_card_measure(void) {
    for (unsigned i = 0; i < 7; ++i) test.card[i][0] = 0;
    const char *fs = card_fs_name();
    snprintf(test.card[0], sizeof test.card[0], "%s", fs ? fs : T(T_I_NO));
    if (!fs) return;
    snprintf(test.card[1], sizeof test.card[1], T(T_C_MB), (unsigned long)card_size_mb());
    // read speed: up to 128 KB of the first chime file or track
    static char path[300];
    snprintf(path, sizeof path, "PI2CLOCK/sounds/chimes/strike01.wav");
    if (!card_exists(path) && lib.ntrack) lib_track_path(&lib, 0, path, sizeof path);
    static uint8_t buf[2048];
    uint32_t total = 0;
    uint64_t t0 = time_us_64();
    if (card_open(path)) { size_t n; while (total < 131072u && (n = card_read(buf, sizeof buf)) > 0) total += (uint32_t)n; card_close(); }
    uint32_t us = (uint32_t)(time_us_64() - t0);
    if (total) snprintf(test.card[2], sizeof test.card[2], T(T_C_KBS), (unsigned long)((uint64_t)total * 1000u / (us ? us : 1u)));
    else snprintf(test.card[2], sizeof test.card[2], "-");
    snprintf(test.card[3], sizeof test.card[3], "%lu", (unsigned long)sd_spi_crc_errors());
    FILINFO fi;
    snprintf(test.card[4], sizeof test.card[4], "%s", T(f_stat("PI2CLOCK", &fi) == FR_OK ? T_I_YES : T_I_NO));
    unsigned chimes = 0;
    char f[48];
    for (unsigned k = 0; k <= 12; ++k) { snprintf(f, sizeof f, "PI2CLOCK/sounds/chimes/strike%02u.wav", k); chimes += card_exists(f); }
    chimes += card_exists("PI2CLOCK/sounds/chimes/half.wav");
    snprintf(test.card[5], sizeof test.card[5], T(T_TRACK_OF), chimes, 14u);
    snprintf(test.card[6], sizeof test.card[6], "%u / %u", lib.ncoll, lib.ntrack);
    printf("[CHECK] card %s %s, read %s, CRC errors %s, PI2CLOCK %s, chimes %s, collections/tracks %s\n", test.card[0],
           test.card[1], test.card[2], test.card[3], test.card[4], test.card[5], test.card[6]);
}

// ---- Check → Микрофон (0.14.9, user: step 1 of the microphone plan) ---------------------------------
// Level: the room's sound as a bar (RMS) with the peak, relative dBFS, not calibrated dB SPL. A press
// starts the speaker check: one second of the room's noise, then a tone at each frequency for 0.6 s
// (after 0.15 s to settle) at the music volume, each shown as dB above the noise: a dead or rattling
// speaker, a loose wire or a missing frequency range shows at once. The microphone is on only here.
static const unsigned mic_hz[] = {100u, 200u, 440u, 1000u, 2000u, 3000u, 5000u, 8000u, 10000u, 12000u};
static const char *const mic_hz_label[] = {"100", "200", "440", "1k", "2k", "3k", "5k", "8k", "10k", "12k"};
#define MIC_FREQS (sizeof mic_hz / sizeof mic_hz[0])
static struct {
    float rms, peak, peak_hold;
    uint64_t next_ms, peak_ms;
    int phase;                       // speaker check: -1 off, 0 noise, 1..N tone N settling/measuring
    bool settled;
    uint64_t phase_ms;
    float floor_db, result[MIC_FREQS];
    unsigned done;
    float win[16]; unsigned win_n;   // the 100 ms levels of the measuring window; the median is the result
} mt;                                // (0.14.10: a power mean let one clap or click make the noise -38 dBFS)

static float mic_median(float *v, unsigned n) {
    for (unsigned i = 1; i < n; ++i) for (unsigned j = i; j > 0 && v[j - 1] > v[j]; --j) { float t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
    return n ? (n & 1u ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2.0f) : -120.0f;
}

static void mic_test_start(void) {
    memset(&mt, 0, sizeof mt);
    mt.rms = mt.peak = mt.peak_hold = -120.0f;
    mt.phase = -1;
    mic_start();
}

static void mic_check_begin(uint64_t now) {
    player_stop();
    mt.phase = 0; mt.settled = false; mt.phase_ms = now; mt.done = 0; mt.win_n = 0;
    float r, p; mic_take(&r, &p, NULL);                          // drop what came before
    puts("[MIC] speaker check: room noise");
}

static void mic_test_service(uint64_t now) {
    mic_service();
    if (now < mt.next_ms) return;
    mt.next_ms = now + 100u;
    float r, p;
    if (!mic_take(&r, &p, NULL)) return;
    mt.rms = r; mt.peak = p;
    if (p > mt.peak_hold || now - mt.peak_ms > 1500u) { mt.peak_hold = p; mt.peak_ms = now; }
    static uint64_t print_ms;
    if (mt.phase == -1 && now - print_ms >= 1000u) {             // the log for USB tests
        print_ms = now;
        printf("[MIC] RMS %.1f dBFS, peak %.1f dBFS%s, lost %lu\n", (double)r, (double)mt.peak_hold,
               mic_right_slot() ? ", data in the right slot" : "", (unsigned long)mic_lost());
    }
    if (mt.phase < 0) return;
    if (!mt.settled) {                                          // a new tone or the start: let it settle
        if (now - mt.phase_ms >= 200u) { mt.settled = true; mt.phase_ms = now; mt.win_n = 0; }
        return;
    }
    if (mt.win_n < 16u) mt.win[mt.win_n++] = r;
    if (now - mt.phase_ms < (mt.phase ? 600u : 1000u)) return;
    float db = mic_median(mt.win, mt.win_n);
    if (mt.phase == 0) { mt.floor_db = db; printf("[MIC] room noise %.1f dBFS\n", (double)db); }
    else {
        mt.result[mt.phase - 1] = db - mt.floor_db; mt.done = (unsigned)mt.phase;
        printf("[MIC] %u Hz: %.1f dBFS, %.1f dB above the noise\n", mic_hz[mt.phase - 1], (double)db, (double)(db - mt.floor_db));
    }
    if ((unsigned)mt.phase >= MIC_FREQS) { player_stop(); mt.phase = -2; puts("[MIC] speaker check done"); return; }
    audio_out_volume(settings.volume);
    player_tone(mic_hz[mt.phase], 44100u);
    ++mt.phase; mt.settled = false; mt.phase_ms = now;
}

static void mic_test_input(const input_event_t *e) {
    uint64_t now = to_ms_since_boot(get_absolute_time());
    if (e->type == INPUT_RELEASE && (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS)) {
        if (mt.phase == -1) mic_check_begin(now);
        else { player_stop(); mt.phase = -1; }                 // back to the level
    } else if (e->type == INPUT_TURN && e->key == KEY_VOLUME_ENC) {
        int v = (int)settings.volume + e->steps * 2;
        settings.volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        audio_out_volume(settings.volume);
    }
}

static void mic_test_draw(void) {
    char a[40], b[48];
    if (mt.phase == -1) {
        snprintf(a, sizeof a, T(T_MIC_LEVEL_FMT), (double)mt.rms, (double)mt.peak_hold);
        if (mic_right_slot()) snprintf(b, sizeof b, "%s", T(T_MIC_RIGHT));
        else if (mic_lost()) snprintf(b, sizeof b, T(T_MIC_LOST_FMT), (unsigned long)mic_lost());
        else snprintf(b, sizeof b, "%s", T(T_MIC_PRESS_CHECK));
        ui_mic_level(T(T_T_MIC), T(T_HINT_TEST_EXIT), mt.rms, mt.peak_hold, a, b);
        return;
    }
    if (mt.phase == 0) {
        snprintf(a, sizeof a, "%s", T(T_MIC_NOISE));
        ui_mic_level(T(T_T_MIC), T(T_HINT_TEST_EXIT), mt.rms, mt.peak_hold, a, "");
        return;
    }
    snprintf(a, sizeof a, T(T_MIC_CHECK_FMT), settings.volume);
    ui_mic_chart(mt.phase == -2 ? T(T_MIC_RESULT) : a, T(T_HINT_TEST_EXIT), mic_hz_label, mt.result, MIC_FREQS, mt.done);
}

static void test_start(test_kind_t k) {
    music_close();
    chime.on = false;
    player_stop();
    memset(&test, 0, sizeof test);
    test.kind = k;
    test.start_ms = to_ms_since_boot(get_absolute_time());
    screen = SCREEN_TEST;
    led_test = k == TEST_LEDS;
    if (k == TEST_SOUND) test_sound_step();
    if (k == TEST_CARD) test_card_measure();
    if (k == TEST_MIC) mic_test_start();
    if (k == TEST_VCMD) vcmd_screen_start();
    snprintf(test.key_text, sizeof test.key_text, "-");
    printf("[CHECK] test %d started\n", (int)k);
}

static void demo_stop(void);
static void test_stop(void) {
    if (test.kind == TEST_SOUND) player_stop();
    if (test.kind == TEST_VOICE) demo_stop();
    if (test.kind == TEST_MIC) { player_stop(); mic_stop(); audio_out_stop(); }   // also the silent clock of the microphone
    if (test.kind == TEST_VCMD) vcmd_screen_stop();
    led_test = false;
    screen = SCREEN_MENU;
    printf("[CHECK] test %d ended\n", (int)test.kind);
}

static void demo_input(const input_event_t *e);
static void test_input(const input_event_t *e) {
    if (test.kind == TEST_KEYS) {                  // every key and encoder is shown
        if (e->type == INPUT_TURN) test.enc[e->key == KEY_VOLUME_ENC] += e->steps;
        else if (e->type == INPUT_PRESS) snprintf(test.key_text, sizeof test.key_text, T(T_K_PRESSED), key_label(e->key));
        else {
            snprintf(test.key_text, sizeof test.key_text, T(T_K_RELEASED), key_label(e->key), (unsigned long)e->held_ms);
            if (e->key == KEY_TIMER_ENC) ++test.enc_press[0];
            if (e->key == KEY_VOLUME_ENC) ++test.enc_press[1];
        }
    }
    if (e->type == INPUT_RELEASE && e->key == KEY_MINUS && e->held_ms >= INPUT_LONG_PRESS_MS) { test_stop(); return; }
    if (test.kind == TEST_KEYS) return;
    if (test.kind == TEST_VOICE) { demo_input(e); return; }
    if (test.kind == TEST_MIC) { mic_test_input(e); return; }
    if (test.kind == TEST_VCMD) { vcmd_screen_input(e); return; }
    if (test.kind == TEST_CARD || test.kind == TEST_SENSORS) {   // 7-8 rows: the encoder scrolls, a press measures again
        if (e->type == INPUT_TURN && e->key == KEY_TIMER_ENC) {
            int st = (int)test.step + (e->steps < 0 ? -1 : 1);
            int last = test.kind == TEST_SENSORS ? 4 : 3;           // sensors: eight rows since 0.9.1
            test.step = (unsigned)(st < 0 ? 0 : st > last ? last : st);
        } else if (e->type == INPUT_RELEASE && (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS) && test.kind == TEST_CARD)
            test_card_measure();
        return;
    }
    bool next = (e->type == INPUT_RELEASE && (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS)) ||
                (e->type == INPUT_TURN && e->key == KEY_TIMER_ENC);
    int dir = e->type == INPUT_TURN && e->steps < 0 ? -1 : 1;
    if (!next) {
        if (e->type == INPUT_TURN && e->key == KEY_VOLUME_ENC && test.kind == TEST_SOUND) {   // volume while testing
            int v = (int)settings.volume + e->steps * 2;
            settings.volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
            audio_out_volume(settings.volume);
        }
        return;
    }
    unsigned n = test.kind == TEST_DISPLAY ? 7u : test.kind == TEST_SOUND ? 4u : 1u;
    test.step = (test.step + n + (unsigned)dir) % n;
    test.start_ms = to_ms_since_boot(get_absolute_time());
    if (test.kind == TEST_SOUND) test_sound_step();
    if (test.kind == TEST_CARD) test_card_measure();
}

static void demo_service(uint64_t now);
static void test_service(uint64_t now) {
    if (screen != SCREEN_TEST) { if (led_test) led_test = false; return; }
    if (test.kind == TEST_VOICE) demo_service(now);
    if (test.kind == TEST_MIC) mic_test_service(now);
    if (test.kind == TEST_SOUND && test.step == 2 && now >= sweep_next_ms) {   // next frequency, then again from 50 Hz
        sweep_i = (sweep_i + 1u) % (sizeof sweep_hz / sizeof sweep_hz[0]);
        sweep_play(now);
    }
    if (test.kind == TEST_SOUND && test.step == 3 && !player_active()) player_bell(3, 2500);   // ring again
}

// ---- Check → Голос и сигналы (0.14.8, user: every message and signal on demand, for a video) ----------
// A list of scenes: the encoder chooses, a press plays. Each scene plays as its real event would (route,
// volume), but always (also in quiet mode and with voice messages off: it was asked for), and changes
// nothing: no timer, alarm or setting is touched. The LEDs show the event's light signal meanwhile.
typedef enum { DS_TIME, DS_HOUR_EXACT, DS_HOUR_PLAIN, DS_MIDNIGHT, DS_DATE, DS_NEXT_ALARM, DS_STRIKES, DS_BEEP, DS_HALF,
               DS_T_START, DS_T_PAUSE, DS_T_RESUME, DS_T_CANCEL, DS_T_FINISH, DS_T_SIGNAL, DS_ALARM, DS_SNOOZE, DS_BIRTHDAY,
               DS_QUIET_ON, DS_QUIET_OFF, DS_BT_ON, DS_BT_OFF, DS_WIFI, DS_AP, DS_WIFI_LOST, DS_COUNT } demo_scene_t;
static const ui_text_t demo_caption[DS_COUNT] = {
    T_D_TIME, T_D_HOUR_EXACT, T_D_HOUR_PLAIN, T_D_MIDNIGHT, T_D_DATE, T_D_NEXT_ALARM, T_D_STRIKES, T_CHIME_BEEP, T_M_HALF,
    T_D_T_START, T_D_T_PAUSE, T_D_T_RESUME, T_D_T_CANCEL, T_D_T_FINISH, T_D_T_SIGNAL, T_D_ALARM, T_D_SNOOZE, T_D_BIRTHDAY,
    T_D_QUIET_ON, T_D_QUIET_OFF, T_D_BT_ON, T_D_BT_OFF, T_D_WIFI, T_D_AP, T_D_WIFI_LOST};
static const char *const demo_phrase[DS_COUNT] = {
    [DS_SNOOZE] = "phrases/alarm.snoozed.wav", [DS_QUIET_ON] = "phrases/sound.silent_mode_on.wav",
    [DS_QUIET_OFF] = "phrases/sound.silent_mode_off.wav", [DS_BT_ON] = "phrases/bt.connected.wav",
    [DS_BT_OFF] = "phrases/bt.disconnected.wav", [DS_WIFI] = "phrases/wifi.connected.wav",
    [DS_AP] = "phrases/wifi.ap_enabled.wav", [DS_WIFI_LOST] = "phrases/wifi.disconnected.wav"};
static int demo_scene = -1;                      // the scene playing (its light shows), -1 none
static uint64_t demo_ms, demo_until_ms;          // start; patterns stop at demo_until_ms
static bool demo_melody;                         // birthday: the melody follows the greeting

static void demo_stop(void) {
    if (chime.on) chime_stop();
    say.on = false;
    player_stop();
    demo_vol = -1; demo_scene = -1; demo_until_ms = 0; demo_melody = false;
}

static void demo_play(unsigned s) {
    if (s >= DS_COUNT) return;
    demo_stop();
    music_close();
    uint64_t now = to_ms_since_boot(get_absolute_time());
    test.step = s; demo_scene = (int)s; demo_ms = now;
    printf("[DEMO] %u %s\n", s + 1u, T(demo_caption[s]));
    speech_plan_t p; speech_clear(&p);
    chime_step_t st = {STEP_BEEP2, 1};
    switch ((demo_scene_t)s) {
    case DS_TIME: say_time(); return;
    case DS_DATE: say_date(); return;
    case DS_NEXT_ALARM: if (next_alarm_plan(&p)) say_play(&p, "demo"); return;
    case DS_HOUR_EXACT: case DS_HOUR_PLAIN: case DS_MIDNIGHT:          // whatever the "ровно" setting says
        speech_set_exact(s != DS_HOUR_PLAIN);
        speech_time(&p, s == DS_MIDNIGHT ? 0u : 17u, 0u);
        speech_set_exact(settings.exact_hour != 0);
        say_next_vol = settings.chime_volume;
        say_play_as(&p, "demo", SAY_ASKED, BR_CHIME);
        return;
    case DS_STRIKES: st = (chime_step_t){STEP_STRIKES, 5}; chime_play(&st, 1, true); return;
    case DS_BEEP: chime_play(&st, 1, true); return;
    case DS_HALF: st = (chime_step_t){STEP_HALF, 1}; chime_play(&st, 1, true); return;
    case DS_T_START: case DS_T_PAUSE: case DS_T_RESUME: case DS_T_CANCEL: case DS_T_FINISH: {
        static const speech_timer_event_t ev[] = {SPEECH_EVENT_STARTED, SPEECH_EVENT_PAUSED, SPEECH_EVENT_RESUMED,
                                                  SPEECH_EVENT_CANCELLED, SPEECH_EVENT_FINISHED};
        speech_timer_event(&p, 0, ev[s - DS_T_START], 5u * 60u, 4u * 60u + 30u);   // a 5-minute timer, 4:30 left
        say_play_as(&p, "demo", SAY_ASKED, BR_TIMER);
        return;
    }
    case DS_T_SIGNAL:
        route_next(BR_TIMER); player_alert(1); player_route_bt(false);
        demo_until_ms = now + 6000u;
        return;
    case DS_ALARM:
        demo_vol = settings.alarm_volume;
        audio_out_volume(settings.alarm_volume);
        route_next(BR_ALARM); player_pattern(alarm_signal, COUNT_OF(alarm_signal), true, "alarm signal"); player_route_bt(false);
        demo_until_ms = now + 8000u;
        return;
    case DS_BIRTHDAY:
        speech_birthday(&p, 42);
        demo_melody = true;
        if (!say_play(&p, "demo")) { player_pattern(birthday_melody, COUNT_OF(birthday_melody), false, "birthday melody"); demo_melody = false; }
        return;
    default:                                                            // confirmations: the clock's speaker
        speech_add(&p, demo_phrase[s]);
        say_play_as(&p, "demo", SAY_ASKED, SAY_ROUTE_CLOCK);
        return;
    }
}

static void demo_service(uint64_t now) {
    if (demo_scene < 0) return;
    if (demo_until_ms && now >= demo_until_ms) { player_stop(); demo_until_ms = 0; demo_vol = -1; }
    if (demo_melody && !say.on && now - demo_ms > 300u) {
        demo_melody = false;
        player_pattern(birthday_melody, COUNT_OF(birthday_melody), false, "birthday melody");
    }
    // the light stays while it sounds and at least 3 s, at most 20 s
    bool sounding = say.on || chime.on || player_active() || demo_melody;
    if ((!sounding && now - demo_ms > 3000u) || now - demo_ms > 20000u) { demo_scene = -1; demo_vol = -1; }
}

static void demo_input(const input_event_t *e) {
    if (e->type == INPUT_TURN && e->key == KEY_TIMER_ENC) {
        int s = (int)test.step + (e->steps < 0 ? -1 : 1);
        test.step = (unsigned)((s + (int)DS_COUNT) % (int)DS_COUNT);
    } else if (e->type == INPUT_RELEASE && (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS)) demo_play(test.step);
    else if (e->type == INPUT_RELEASE && e->key != KEY_MINUS) demo_stop();            // any other key: silence
    else if (e->type == INPUT_TURN && e->key == KEY_VOLUME_ENC) {                      // the music volume
        int v = (int)settings.volume + e->steps * 2;
        settings.volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    }
}

static void demo_leds(uint64_t now, sig_state_t *st) {
    (void)now;
    if (screen != SCREEN_TEST || test.kind != TEST_VOICE || demo_scene < 0) return;
    switch ((demo_scene_t)demo_scene) {
    case DS_HOUR_EXACT: case DS_HOUR_PLAIN: case DS_MIDNIGHT: case DS_STRIKES: case DS_BEEP:
        st->chime_wave = true; st->chime_ms = demo_ms; break;
    case DS_HALF: st->half_glow = true; st->half_ms = demo_ms; break;
    case DS_T_START: case DS_T_RESUME: st->timer_state[0] = G2_TIMER_RUNNING; st->timer_left_ms[0] = 270000u; break;
    case DS_T_PAUSE: st->timer_state[0] = G2_TIMER_PAUSED; break;
    case DS_T_FINISH: case DS_T_SIGNAL: st->finished_timer = 0; st->finished_ms = demo_ms; break;
    case DS_ALARM: st->alarm_ringing = true; st->ring_started_ms = demo_ms; break;
    case DS_SNOOZE: st->snoozed = true; break;
    case DS_BIRTHDAY: st->birthday = true; break;
    case DS_QUIET_ON: case DS_QUIET_OFF: case DS_BT_ON: case DS_BT_OFF: case DS_WIFI: case DS_AP:
        st->flash = SIG_FLASH_OK; st->flash_ms = demo_ms; break;
    case DS_WIFI_LOST: st->flash = SIG_FLASH_ERROR; st->flash_ms = demo_ms; break;
    default: break;
    }
}

// LED colours of the test (overrides the signals while it runs).
static bool test_leds(uint64_t now, sig_rgb_t rgb[4], ui_text_t *what, unsigned *led) {
    if (!led_test) return false;
    unsigned step = (unsigned)((now - test.start_ms) / 1000u) % 8u;
    static const sig_rgb_t c[4] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
    static const ui_text_t names[4] = {T_L_RED, T_L_GREEN, T_L_BLUE, T_L_WHITE};
    memset(rgb, 0, 4 * sizeof *rgb);
    if (step < 4) { for (unsigned i = 0; i < 4; ++i) rgb[i] = c[step]; *what = names[step]; *led = 0; }
    else { rgb[step - 4] = c[3]; *what = T_L_LED_N; *led = step - 3; }      // a white dot runs 1 -> 4
    return true;
}

static void test_draw(uint64_t now) {
    if (test.kind == TEST_DISPLAY) {                // no text: the whole panel shows the pattern
        ssd1322_shift(0, 0);
        switch (test.step) {
        case 0: fb_clear(15); break;                                        // white: burnt areas look darker
        case 1: fb_clear(0); for (int g = 0; g < 16; ++g) fb_rect(g * 16, 0, 16, OLED_H, (uint8_t)g); break;  // 16 grey levels
        case 2: case 3:                                                     // checkerboard and its inverse
            fb_clear(0);
            for (int y = 0; y < OLED_H; ++y) for (int x = 0; x < OLED_W; ++x) if (((x + y) & 1) == (int)(test.step - 2)) fb_pixel(x, y, 15);
            break;
        case 4:                                                             // frame and cross: edges and alignment
            fb_clear(0);
            fb_rect(0, 0, OLED_W, 1, 15); fb_rect(0, OLED_H - 1, OLED_W, 1, 15); fb_rect(0, 0, 1, OLED_H, 15); fb_rect(OLED_W - 1, 0, 1, OLED_H, 15);
            fb_rect(0, OLED_H / 2, OLED_W, 1, 8); fb_rect(OLED_W / 2, 0, 1, OLED_H, 8);
            break;
        case 5: fb_clear(4); break;                                         // dim grey: uneven ageing shows best
        default: fb_clear(0); break;                                        // black: pixels that stay lit
        }
        ssd1322_flush();
        return;
    }
    if (test.kind == TEST_MIC) { mic_test_draw(); return; }
    if (test.kind == TEST_VCMD) { vcmd_screen_draw(); return; }
    if (test.kind == TEST_VOICE) {
        char n[12];
        snprintf(n, sizeof n, "%u / %u", test.step + 1u, (unsigned)DS_COUNT);
        ui_demo(T(T_T_VOICE), n, T(demo_caption[test.step % DS_COUNT]), T(demo_scene >= 0 ? T_HINT_TEST_EXIT : T_D_HINT),
                demo_scene == (int)test.step);
        return;
    }
    ui_menu_t m;
    memset(&m, 0, sizeof m);
    m.hint = T(T_HINT_TEST_EXIT);
    static char v[6][40];
    switch (test.kind) {
    case TEST_KEYS:
        m.title = T(T_T_KEYS);
        snprintf(v[0], sizeof v[0], T(T_K_TURN_PRESS), test.enc[0], test.enc_press[0]);
        snprintf(v[1], sizeof v[1], T(T_K_TURN_PRESS), test.enc[1], test.enc_press[1]);
        m.rows[0] = (ui_menu_row_t){T(T_K_KEY), test.key_text};
        m.rows[1] = (ui_menu_row_t){T(T_K_TIMER_ENC), v[0]};
        m.rows[2] = (ui_menu_row_t){T(T_K_VOLUME_ENC), v[1]};
        m.count = 3;
        break;
    case TEST_LEDS: {
        sig_rgb_t rgb[4];
        ui_text_t what = T_L_RED;
        unsigned led = 0;
        test_leds(now, rgb, &what, &led);
        m.title = T(T_M_LEDS);
        if (led) snprintf(v[0], sizeof v[0], T(what), led); else snprintf(v[0], sizeof v[0], "%s", T(what));
        snprintf(v[1], sizeof v[1], "%u / 255", leds_get_brightness());
        m.rows[0] = (ui_menu_row_t){T(T_L_NOW), v[0]};
        m.rows[1] = (ui_menu_row_t){T(T_M_LED_BRIGHTNESS), v[1]};
        m.count = 2;
        break;
    }
    case TEST_SOUND:
        m.title = T(T_T_SOUND);
        if (test.step < 2) snprintf(v[0], sizeof v[0], T(T_S_TONE), test.step ? 1000u : 440u);
        else if (test.step == 2) snprintf(v[0], sizeof v[0], T(T_S_TONE), sweep_hz[sweep_i]);   // the frequency heard
        else snprintf(v[0], sizeof v[0], "%s", T(T_S_BELL));
        snprintf(v[1], sizeof v[1], "%u %%", settings.volume);
        m.rows[0] = (ui_menu_row_t){T(test.step == 2 ? T_S_SWEEP : T_T_SOUND), v[0]};
        m.rows[1] = (ui_menu_row_t){T(T_S_VOLUME), v[1]};
        m.rows[2] = (ui_menu_row_t){T(T_HINT_TEST_NEXT), ""};
        m.count = 3;
        break;
    case TEST_CARD: {
        static const ui_text_t labels[7] = {T_C_FS, T_C_SIZE, T_C_SPEED, T_C_CRC, T_C_FOLDER, T_C_CHIMES, T_C_COLLS};
        m.title = T(T_I_CARD);
        for (unsigned i = 0; i < 7; ++i) m.rows[i] = (ui_menu_row_t){T(labels[i]), test.card[i]};
        m.count = test.card[1][0] ? 7 : 1;
        m.first = test.step;                         // scrolled with the encoder (see below)
        break;
    }
    case TEST_SENSORS: {
        m.title = T(T_T_SENSORS);
        const ds1302_datetime_t *t = &view.local;
        if (view.rtc_ok) snprintf(v[0], sizeof v[0], "%02u.%02u.%04u %02u:%02u:%02u", t->day, t->month, t->year, t->hour, t->minute, t->second);
        else snprintf(v[0], sizeof v[0], "-");
        float c = 0, p = 0, h = 0;
        bool ok = bme280_read(&c, &p, &h);
        if (ok) snprintf(v[1], sizeof v[1], "%.1f °C", (double)c); else snprintf(v[1], sizeof v[1], "-");
        if (ok && bme280_has_humidity()) snprintf(v[2], sizeof v[2], "%.0f %%", (double)h); else snprintf(v[2], sizeof v[2], "-");
        if (ok) snprintf(v[3], sizeof v[3], "%.0f hPa", (double)p); else snprintf(v[3], sizeof v[3], "-");
        unsigned long min = (unsigned long)(now / 60000u);
        snprintf(v[4], sizeof v[4], T(T_SN_UPTIME_FMT), min / 60u, min % 60u);
        if (radio_ok) snprintf(v[5], sizeof v[5], T(T_I_DBM), (int)rssi); else snprintf(v[5], sizeof v[5], "-");
        m.rows[0] = (ui_menu_row_t){T(T_SN_TIME), v[0]};
        m.rows[1] = (ui_menu_row_t){T(T_SN_RTC), T(view.rtc_ok && !view.rtc_osf ? T_SN_OK : T_SN_LOST)};
        m.rows[2] = (ui_menu_row_t){T(T_SN_TEMP), v[1]};
        m.rows[3] = (ui_menu_row_t){T(T_SN_HUM), v[2]};
        m.rows[4] = (ui_menu_row_t){T(T_SN_PRESS), v[3]};
        m.rows[5] = (ui_menu_row_t){T(T_I_SIGNAL), v[5]};
        m.rows[6] = (ui_menu_row_t){T(T_M_BT), T(bt_state() == 2 ? T_BT_CONNECTED : bt_state() == 1 ? T_I_CONNECTING :
                                                  settings.bt_addr[0] ? T_BT_DISCONNECTED : T_BT_NONE)};
        m.rows[7] = (ui_menu_row_t){T(T_SN_UPTIME), v[4]};
        m.count = 8;
        m.first = test.step;
        break;
    }
    default: break;
    }
    ui_menu(&m);
}

// ---- SETTINGS menu (0.5.0, structure approved 2026-11-30) --------------------------------------
// Navigation is app/menu.c (host-tested); here the values are applied and the screens filled.
static menu_t menu;
static uint64_t sync_watch_until_ms;           // "Сверить по сети": waiting for the result (0.5.1)
static const char *menu_hint;
static bool menu_hint_strong;
static uint64_t menu_hint_until_ms;
static const ui_text_t menu_label[MI_COUNT] = {
    [MI_DISPLAY] = T_M_DISPLAY, [MI_LANGUAGE] = T_M_LANGUAGE, [MI_TIME] = T_M_TIME, [MI_NETWORK] = T_M_NETWORK,
    [MI_ABOUT] = T_M_ABOUT, [MI_FACE] = T_M_FACE, [MI_FONT] = T_M_FONT, [MI_BRIGHTNESS] = T_M_BRIGHTNESS,
    [MI_FLIP] = T_M_FLIP, [MI_SHIFT] = T_M_SHIFT, [MI_TEST] = T_M_TEST, [MI_T_DISPLAY] = T_M_DISPLAY,
    [MI_T_KEYS] = T_T_KEYS, [MI_T_LEDS] = T_M_LEDS, [MI_T_SOUND] = T_T_SOUND, [MI_T_CARD] = T_I_CARD, [MI_T_SENSORS] = T_T_SENSORS, [MI_T_VOICE] = T_T_VOICE, [MI_T_MIC] = T_T_MIC, [MI_SYNC] = T_M_SYNC, [MI_SET_TIME] = T_M_SET_TIME, [MI_LEDS] = T_M_LEDS,
    [MI_LED_BRIGHTNESS] = T_M_LED_BRIGHTNESS, [MI_LED_NIGHT] = T_M_LED_NIGHT, [MI_LED_NIGHT_FROM] = T_M_LED_NIGHT_FROM, [MI_LED_NIGHT_TO] = T_M_LED_NIGHT_TO, [MI_BRIGHTNESS_NIGHT] = T_M_BRIGHTNESS_NIGHT, [MI_QUIET] = T_M_QUIET, [MI_SIGNALS] = T_M_SIGNALS, [MI_VCMD] = T_VC_TITLE,
    [MI_QUIET_ON] = T_M_QUIET_SCHEDULE, [MI_QA_ALARM] = T_QE_ALARM, [MI_QA_TIMER] = T_QE_TIMER,
    [MI_QA_CHIME] = T_M_CHIME, [MI_QA_HALF] = T_M_HALF, [MI_QA_BIRTHDAY] = T_QE_BIRTHDAY, [MI_QUIET_START] = T_M_QUIET_FROM, [MI_QUIET_END] = T_M_QUIET_TO,
    [MI_QUIET_OFF_START] = T_M_QUIET_OFF_FROM, [MI_QUIET_OFF_END] = T_M_QUIET_OFF_TO, [MI_QUIET_DAYS] = T_M_QUIET_DAYS,
    [MI_CHIME] = T_M_CHIME, [MI_CHIME_MELODY] = T_M_MELODY, [MI_HALF] = T_M_HALF, [MI_CHIME_VOLUME] = T_M_CHIME_VOLUME, [MI_VOICE] = T_M_VOICE, [MI_EXACT] = T_M_EXACT,
    [MI_BT] = T_M_BT, [MI_BT_SPEAKER] = T_BT_SPEAKER, [MI_BT_CONNECT] = T_BT_CONNECTION, [MI_BT_VOLUME] = T_BT_VOLUME,
    [MI_BT_R_MUSIC] = T_BT_R_MUSIC, [MI_BT_R_CHIME] = T_BT_R_CHIME, [MI_BT_R_ALARM] = T_QE_ALARM, [MI_BT_R_TIMER] = T_QE_TIMER,
    [MI_BT_FORGET] = T_BT_FORGET, [MI_VOLUME] = T_VOLUME, [MI_ALARM_VOLUME] = T_M_ALARM_VOLUME, [MI_ALARM_RAMP] = T_M_ALARM_RAMP, [MI_NET_SELECT] = T_NET_SELECT, [MI_NET_INFO] = T_NET_INFO};
static const ui_text_t face_names[4] = {T_FACE_CLASSIC, T_FACE_SEG, T_FACE_PIXEL, T_FACE_SMOOTH};

static int contrast_level(uint8_t c) { int l = ((int)c + 1) / 16; return l < 1 ? 1 : l > 16 ? 16 : l; }

// Night brightness (0.8.3): night is the quiet-hours window (also when its schedule is off); the display
// and the LEDs use their night levels then. A value being changed in the menu is left alone.
static int shown_contrast = -1, shown_led = -1;
static bool night_now(void) {
    const ds1302_datetime_t *t = trusted_local();
    if (!t) return false;
    chime_cfg_t c = chime_config();
    c.quiet_on = true;
    return chime_quiet(&c, t->hour * 60u + t->minute);
}
// The LEDs' own night (0.14.0, user: not tied to quiet hours); start == end: no night.
static bool led_night_now(void) {
    const ds1302_datetime_t *t = trusted_local();
    if (!t) return false;
    chime_cfg_t c = {0};
    c.quiet_on = true; c.quiet_start = settings.led_night_start; c.quiet_end = settings.led_night_end;
    return chime_quiet(&c, t->hour * 60u + t->minute);
}
static void brightness_service(void) {
    if (screen == SCREEN_MENU && menu.mode == MENU_VALUE &&
        (menu.open == MI_BRIGHTNESS || menu.open == MI_BRIGHTNESS_NIGHT || menu.open == MI_LED_BRIGHTNESS || menu.open == MI_LED_NIGHT)) return;
    bool night = night_now();
    int c = night ? settings.oled_contrast_night : settings.oled_contrast;
    int l = led_level_value[led_night_now() ? settings.led_level_night : settings.led_level];
    if (c != shown_contrast) { ssd1322_contrast((uint8_t)c); shown_contrast = c; }
    if (l != shown_led) { leds_brightness((unsigned)l); shown_led = l; }
}

static void menu_fill_ctx(menu_ctx_t *c) {
    memset(c, 0, sizeof *c);
    c->value[MI_LANGUAGE] = settings.ui_lang;
    c->value[MI_FACE] = settings.clock_face;
    c->value[MI_FONT] = settings.font_smooth ? 1 : 0;
    c->value[MI_BRIGHTNESS] = contrast_level(settings.oled_contrast);
    c->value[MI_BRIGHTNESS_NIGHT] = contrast_level(settings.oled_contrast_night);
    c->value[MI_LED_NIGHT] = settings.led_level_night;
    c->value[MI_LED_NIGHT_FROM] = settings.led_night_start / 15;
    c->value[MI_LED_NIGHT_TO] = settings.led_night_end / 15;
    c->value[MI_FLIP] = settings.oled_flip ? 1 : 0;
    c->value[MI_SHIFT] = settings.oled_shift ? 1 : 0;
    c->value[MI_LED_BRIGHTNESS] = settings.led_level;
    c->value[MI_QUIET_ON] = settings.quiet_on ? 1 : 0;
    c->value[MI_QUIET_START] = settings.quiet_start / 15;
    c->value[MI_QUIET_END] = settings.quiet_end / 15;
    c->value[MI_QUIET_OFF_START] = settings.quiet_off_start / 15;
    c->value[MI_QUIET_OFF_END] = settings.quiet_off_end / 15;
    for (unsigned d = 0; d < 7u; ++d) c->value[MI_QD_1 + d] = (settings.quiet_off_days >> d) & 1u;
    for (unsigned i = 0; i < QE_COUNT; ++i) c->value[MI_QA_ALARM + i] = settings.quiet_actions[i];
    c->value[MI_CHIME] = settings.chime_mode;
    c->value[MI_CHIME_MELODY] = settings.chime_melody ? 1 : 0;
    c->value[MI_HALF] = settings.chime_half ? 1 : 0;
    c->value[MI_CHIME_VOLUME] = (settings.chime_volume + 2) / 5;
    c->value[MI_VOICE] = settings.voice_msgs;
    c->value[MI_EXACT] = settings.exact_hour;
    c->value[MI_BT_VOLUME] = settings.bt_volume;
    c->value[MI_VOLUME] = (settings.volume + 1) / 2;
    c->value[MI_ALARM_VOLUME] = (settings.alarm_volume + 2) / 5;
    c->value[MI_ALARM_RAMP] = settings.alarm_ramp ? 1 : 0;
    for (unsigned i = 0; i < 4u; ++i) c->value[MI_BT_R_MUSIC + i] = settings.bt_route[i];
    if (view.rtc_ok && !view.rtc_osf) {
        c->year = view.local.year; c->month = view.local.month; c->day = view.local.day;
        c->hour = view.local.hour; c->minute = view.local.minute;
    } else { c->year = 2026; c->month = 1; c->day = 1; }
}

// Live effect of a value (also used to restore the old one). The clock face is only previewed.
static void menu_apply(menu_item_t it, int v) {
    switch (it) {
    case MI_LANGUAGE: i18n_set((ui_lang_t)v); break;
    case MI_FONT: fb_font_pixel(v == 0); break;
    case MI_BRIGHTNESS: case MI_BRIGHTNESS_NIGHT: ssd1322_contrast((uint8_t)(v * 16 - 1)); shown_contrast = -1; break;
    case MI_FLIP: ssd1322_flip(v != 0); break;
    case MI_LED_BRIGHTNESS: case MI_LED_NIGHT:   // leds_update() lights them while editing
        leds_brightness(led_level_value[v < 0 ? 0u : v > (int)LED_LEVELS ? LED_LEVELS : (unsigned)v]); shown_led = -1; break;
    case MI_CHIME_VOLUME: chime_volume_draft = v * 5; break;
    case MI_VOLUME: menu_vol_draft = v * 2; break;
    case MI_ALARM_VOLUME: menu_alarm_vol = v * 5; break;
    case MI_ALARM_RAMP: menu_alarm_ramp = v; break;
    case MI_BT_VOLUME: bt_set_volume((uint8_t)v); break;          // heard at once on the speaker
    default: break;
    }
}

static void menu_say(ui_text_t id, bool strong) {
    menu_hint = T(id); menu_hint_strong = strong;
    menu_hint_until_ms = to_ms_since_boot(get_absolute_time()) + 3000u;
}

// Result of "Сверить по сети" (0.5.1, user request: show the success, not only "request sent").
static void sync_result(bool ok) {
    sync_watch_until_ms = 0;
    feedback(ok);
    printf("[MENU] NTP check %s\n", ok ? "succeeded" : "failed");
    if (screen == SCREEN_MENU) menu_say(ok ? T_HINT_SYNC_OK : T_HINT_SYNC_FAIL, true);
    else ui_overlay(T(ok ? T_HINT_SYNC_OK : T_HINT_SYNC_FAIL), "", 2000);
}
static void sync_watch(uint64_t now) {
    if (!sync_watch_until_ms) return;
    network_reference_status_t ref = network_time_reference_status(now);
    if (now >= sync_watch_until_ms || (ref.failed && !ref.requesting)) sync_result(false);
}

// The values being tried in the menu are dropped and their previews stopped (1.2.0).
static void menu_drafts_clear(void) {
    chime_volume_draft = -1; menu_vol_draft = -1; menu_alarm_vol = -1; menu_alarm_ramp = -1;
    if (chime.preview) chime_stop();
    if (alarm_preview && screen == SCREEN_MENU) preview_stop();
}

static void menu_exit(void) { menu_drafts_clear(); screen = SCREEN_HOME; menu_hint = NULL; puts("[MENU] closed"); }

static void menu_handle(menu_result_t r) {
    switch (r.kind) {
    case MENU_R_PREVIEW: menu_apply(r.item, r.value); chime_preview(r.item, r.value); break;
    case MENU_R_REVERT:
        menu_apply(r.item, r.value);
        menu_drafts_clear();
        break;
    case MENU_R_COMMIT:
        menu_apply(r.item, r.value);
        menu_drafts_clear();
        switch (r.item) {
        case MI_LANGUAGE: settings.ui_lang = (uint8_t)r.value; break;
        case MI_FACE: settings.clock_face = (uint8_t)r.value; break;
        case MI_FONT: settings.font_smooth = (uint8_t)r.value; break;
        case MI_BRIGHTNESS: settings.oled_contrast = (uint8_t)(r.value * 16 - 1); break;
        case MI_FLIP: settings.oled_flip = (uint8_t)r.value; break;
        case MI_SHIFT: settings.oled_shift = (uint8_t)r.value; break;
        case MI_LED_BRIGHTNESS: settings.led_level = (uint8_t)r.value; break;
        case MI_LED_NIGHT: settings.led_level_night = (uint8_t)r.value; break;
        case MI_LED_NIGHT_FROM: settings.led_night_start = (uint16_t)(r.value * 15); break;
        case MI_LED_NIGHT_TO: settings.led_night_end = (uint16_t)(r.value * 15); break;
        case MI_BRIGHTNESS_NIGHT: settings.oled_contrast_night = (uint8_t)(r.value * 16 - 1); break;
        case MI_QUIET_ON: settings.quiet_on = (uint8_t)r.value; break;
        case MI_QUIET_START: settings.quiet_start = (uint16_t)(r.value * 15); break;
        case MI_QUIET_END: settings.quiet_end = (uint16_t)(r.value * 15); break;
        case MI_QUIET_OFF_START: settings.quiet_off_start = (uint16_t)(r.value * 15); break;
        case MI_QUIET_OFF_END: settings.quiet_off_end = (uint16_t)(r.value * 15); break;
        case MI_QD_1: case MI_QD_2: case MI_QD_3: case MI_QD_4: case MI_QD_5: case MI_QD_6: case MI_QD_7: {
            unsigned bit = 1u << (r.item - MI_QD_1);
            settings.quiet_off_days = (uint8_t)(r.value ? settings.quiet_off_days | bit : settings.quiet_off_days & ~bit);
            break;
        }
        case MI_QA_ALARM: case MI_QA_TIMER: case MI_QA_CHIME: case MI_QA_HALF: case MI_QA_BIRTHDAY:
            settings.quiet_actions[r.item - MI_QA_ALARM] = (uint8_t)r.value; break;
        case MI_CHIME: settings.chime_mode = (uint8_t)r.value; break;
        case MI_EXACT: settings.exact_hour = (uint8_t)r.value; speech_set_exact(r.value != 0); break;
        case MI_CHIME_MELODY: settings.chime_melody = (uint8_t)r.value; break;
        case MI_HALF: settings.chime_half = (uint8_t)r.value; break;
        case MI_CHIME_VOLUME: settings.chime_volume = (uint8_t)(r.value * 5); break;
        case MI_VOLUME: settings.volume = (uint8_t)(r.value * 2); break;
        case MI_ALARM_VOLUME: settings.alarm_volume = (uint8_t)(r.value * 5); break;
        case MI_ALARM_RAMP: settings.alarm_ramp = (uint8_t)r.value; break;
        case MI_VOICE: settings.voice_msgs = (uint8_t)r.value; break;
        case MI_BT_VOLUME: settings.bt_volume = (uint8_t)r.value; break;
        case MI_BT_R_MUSIC: case MI_BT_R_CHIME: case MI_BT_R_ALARM: case MI_BT_R_TIMER:
            settings.bt_route[r.item - MI_BT_R_MUSIC] = (uint8_t)r.value; break;
        default: break;
        }
        settings_save(&settings);
        printf("[MENU] item %d = %d saved\n", (int)r.item, r.value);
        menu_say(T_HINT_SAVED, true);
        feedback(true);
        break;
    case MENU_R_ACTION:
        if (r.item == MI_VCMD) { test_start(TEST_VCMD); break; }
        if (r.item >= MI_T_DISPLAY && r.item <= MI_T_MIC) { test_start((test_kind_t)(r.item - MI_T_DISPLAY)); break; }
        if (r.item == MI_BT_SPEAKER) { bt_list_open(); break; }
        if (r.item == MI_NET_SELECT) { net_list_open(); break; }
        if (r.item == MI_BT_CONNECT) { bt_connect_toggle(); break; }
        if (r.item == MI_BT_FORGET) { bt_forget(); break; }
        {                                          // MI_SYNC: compare the clock with the Internet now
        bool ready = radio_ok && network_time_home_status(to_ms_since_boot(get_absolute_time())).state == NETWORK_HOME_READY;
        if (ready) {
            network_time_request();
            sync_watch_until_ms = to_ms_since_boot(get_absolute_time()) + 20000u;
            menu_say(T_HINT_SYNCING, false);
            menu_hint_until_ms = sync_watch_until_ms;          // until the result arrives
            puts("[MENU] NTP requested");
        }
        else { menu_say(T_NO_NETWORK, true); feedback(false); puts("[MENU] NTP refused: no network"); }
        break;
    }
    case MENU_R_SET_TIME: {
        ds1302_datetime_t t = {menu.dt[DT_YEAR], (uint8_t)menu.dt[DT_MONTH], (uint8_t)menu.dt[DT_DAY], 0,
                               (uint8_t)menu.dt[DT_HOUR], (uint8_t)menu.dt[DT_MINUTE], 0};
        if (!clock_berlin_local_valid(&t)) {   // the hour skipped when the clocks go forward
            menu.mode = MENU_DATETIME; menu.field = DT_HOUR;
            menu_say(T_HINT_BAD_TIME, true); feedback(false);
        } else if (rtc_write_local(&t)) {
            if (radio_ok) network_time_manual_adjusted();
            printf("[RTC] set from the menu to %04u-%02u-%02u %02u:%02u\n", t.year, t.month, t.day, t.hour, t.minute);
            menu_say(T_HINT_TIME_SET, true); feedback(true);
        } else { menu_say(T_HINT_RTC_FAIL, true); feedback(false); }
        break;
    }
    case MENU_R_EXIT: menu_exit(); break;
    case MENU_R_NONE: break;
    }
}

static void menu_start(void) {
    menu_open(&menu);
    menu_hint = NULL;
    screen = SCREEN_MENU;
    puts("[MENU] opened");
}

// Information pages: rows of label and value.
static unsigned menu_info_rows(menu_item_t page, ui_menu_row_t rows[MENU_MAX_ROWS]) {
    static char ip[20], dbm[20], ago[32], tracks[12];
    unsigned n = 0;
    if (page == MI_NET_INFO && net.direct) {             // the clock's own network (0.10.0)
        static char phones[8];
        rows[n++] = (ui_menu_row_t){T(T_NET_MODE), T(T_NET_DIRECT_SHORT)};
        rows[n++] = (ui_menu_row_t){T(T_NET_AP), net.ap_ssid};
        rows[n++] = (ui_menu_row_t){T(T_NET_PASSWORD), settings.ap_password};
        rows[n++] = (ui_menu_row_t){T(T_NET_ADDRESS), WD_AP_ADDRESS};
        snprintf(phones, sizeof phones, "%u", wd_clients());
        rows[n++] = (ui_menu_row_t){T(T_NET_PHONES), phones};
    } else if (page == MI_NET_INFO) {
        uint64_t now = to_ms_since_boot(get_absolute_time());
        network_home_status_t home = {NETWORK_HOME_OFFLINE, 0};
        network_reference_status_t ref = {0};
        if (radio_ok) { home = network_time_home_status(now); ref = network_time_reference_status(now); }
        bool ready = radio_ok && home.state == NETWORK_HOME_READY;
        ui_text_t st = !radio_ok ? T_RADIO_OFF : home.state == NETWORK_HOME_UNCONFIGURED ? T_I_NOT_SET_UP :
                       ready ? T_I_CONNECTED : home.state == NETWORK_HOME_CONNECTING || home.state == NETWORK_HOME_ADDRESS ?
                       T_I_CONNECTING : T_NO_NETWORK;
        rows[n++] = (ui_menu_row_t){T(T_NET_MODE), T(T_NET_HOME)};
        rows[n++] = (ui_menu_row_t){T(T_I_STATE), T(st)};
        // the network name is shown on the OLED only, never printed (USB log, reports)
        const char *name = radio_ok ? network_time_ssid() : "";
        rows[n++] = (ui_menu_row_t){T(T_I_NAME), name && name[0] ? name : "-"};
        snprintf(ip, sizeof ip, "-");
        if (ready) {
            cyw43_arch_lwip_begin();
            snprintf(ip, sizeof ip, "%s", ip4addr_ntoa(netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA])));
            cyw43_arch_lwip_end();
        }
        rows[n++] = (ui_menu_row_t){T(T_I_IP), ip};
        if (ready) snprintf(dbm, sizeof dbm, T(T_I_DBM), (int)rssi); else snprintf(dbm, sizeof dbm, "-");
        rows[n++] = (ui_menu_row_t){T(T_I_SIGNAL), dbm};
        if (!ref.synced) snprintf(ago, sizeof ago, "%s", T(T_I_NEVER));
        else if (ref.sync_age < 7200u) snprintf(ago, sizeof ago, T(T_I_AGO_MIN), (unsigned long)(ref.sync_age / 60u));
        else snprintf(ago, sizeof ago, T(T_I_AGO_H), (unsigned long)(ref.sync_age / 3600u));
        rows[n++] = (ui_menu_row_t){T(T_I_CHECKED), ago};
    } else if (page == MI_ABOUT) {
        rows[n++] = (ui_menu_row_t){T(T_I_MODEL), CLOCK_DEVICE_MODEL};
        rows[n++] = (ui_menu_row_t){T(T_I_VERSION), G2_FIRMWARE_VERSION};
        rows[n++] = (ui_menu_row_t){T(T_I_BUILD), __DATE__};
        rows[n++] = (ui_menu_row_t){T(T_I_CARD), T(sd_ok ? T_I_CARD_OK : T_CARD_ERROR)};
        snprintf(tracks, sizeof tracks, "%u", sd_ok ? lib.ntrack : 0u);
        rows[n++] = (ui_menu_row_t){T(T_I_TRACKS), tracks};
        rows[n++] = (ui_menu_row_t){T(T_I_SENSOR), T(bme280_present() ? T_I_YES : T_I_NO)};
        rows[n++] = (ui_menu_row_t){T(T_I_AUTHOR), "Kostiantyn Vynohradov"};   // 0.14.5 (user)
        rows[n++] = (ui_menu_row_t){T(T_I_WEBSITE), "elektroniker.help"};
    }
    return n;
}

static const char *menu_value_text(menu_item_t it, int v, char *buf, unsigned size) {
    switch (it) {
    case MI_LANGUAGE: return i18n_text((ui_lang_t)v, T_LANGUAGE_NAME);   // each language in its own name
    case MI_FACE: return T(face_names[v & 3]);
    case MI_FONT: return T(v ? T_FACE_SMOOTH : T_FACE_PIXEL);
    case MI_BRIGHTNESS: snprintf(buf, size, "%d / 16", v); return buf;
    case MI_FLIP: case MI_SHIFT: return T(v ? T_ON : T_OFF);
    case MI_LED_BRIGHTNESS: case MI_LED_NIGHT: if (!v) return T(T_OFF); snprintf(buf, size, "%d / 20", v); return buf;
    case MI_BRIGHTNESS_NIGHT: snprintf(buf, size, "%d / 16", v); return buf;
    case MI_QUIET_ON: case MI_CHIME_MELODY: case MI_HALF: case MI_EXACT: return T(v ? T_ON : T_OFF);
    case MI_QD_1: case MI_QD_2: case MI_QD_3: case MI_QD_4: case MI_QD_5: case MI_QD_6: case MI_QD_7: return T(v ? T_ON : T_OFF);
    case MI_QUIET_START: case MI_QUIET_END: case MI_QUIET_OFF_START: case MI_QUIET_OFF_END: case MI_LED_NIGHT_FROM: case MI_LED_NIGHT_TO: snprintf(buf, size, "%02d:%02d", v / 4, v % 4 * 15); return buf;
    case MI_CHIME: return T(v == 1 ? T_CHIME_STRIKES : v == 2 ? T_CHIME_BEEP : v == 3 ? T_CHIME_VOICE : T_OFF);
    case MI_CHIME_VOLUME: snprintf(buf, size, "%d %%", v * 5); return buf;
    case MI_VOICE: return T(v == 2 ? T_VOICE_ALL : v == 1 ? T_VOICE_IMPORTANT : T_OFF);
    case MI_QA_ALARM: case MI_QA_TIMER: case MI_QA_CHIME: case MI_QA_HALF: case MI_QA_BIRTHDAY:
        return T(v == QA_LIGHT ? T_QA_LIGHT : v == QA_NOTHING ? T_QA_NOTHING : T_QA_SOUND);
    case MI_BT_VOLUME: snprintf(buf, size, "%d / 30", v); return buf;
    case MI_VOLUME: snprintf(buf, size, "%d %%", v * 2); return buf;
    case MI_ALARM_VOLUME: snprintf(buf, size, "%d %%", v * 5); return buf;
    case MI_ALARM_RAMP: return T(v ? T_ON : T_OFF);
    case MI_BT_R_MUSIC: case MI_BT_R_CHIME: case MI_BT_R_ALARM: case MI_BT_R_TIMER: return T(v ? T_BT_SPEAKER : T_BT_OUT_CLOCK);
    case MI_BT_SPEAKER: return settings.bt_addr[0] ? (settings.bt_name[0] ? settings.bt_name : settings.bt_addr) : T(T_BT_NONE);
    case MI_BT_CONNECT: { unsigned st = bt_state(); return T(st == 2 ? T_BT_CONNECTED : st == 1 ? T_I_CONNECTING : T_BT_DISCONNECTED); }
    default: return "";
    }
}

static void menu_draw(uint64_t now) {
    const char *hint = menu_hint && now < menu_hint_until_ms ? menu_hint : NULL;
    bool strong = hint && menu_hint_strong;
    if (menu.mode == MENU_VALUE && menu.open == MI_FACE) {   // live preview of the clock face
        ui_clock_t pv = view;
        pv.clock_face = (uint8_t)menu.draft;
        pv.preview_label = T(face_names[menu.draft & 3]);
        ui_clock(&pv);
        return;
    }
    if (menu.mode == MENU_DATETIME) {
        static const ui_text_t fields[DT_FIELDS] = {T_F_DAY, T_F_MONTH, T_F_YEAR, T_F_HOUR, T_F_MINUTE};
        ui_menu_datetime(T(T_M_SET_TIME), menu.dt, menu.field, T(fields[menu.field]), hint ? hint : T(T_HINT_NEXT_BACK));
        return;
    }
    ui_menu_t m;
    memset(&m, 0, sizeof m);
    static char values[MENU_MAX_ROWS][16];
    if (menu.mode == MENU_INFO) {
        m.title = T(menu_label[menu.open]);
        m.count = menu_info_rows(menu.open, m.rows);
        m.first = menu.scroll;
    } else {
        menu_ctx_t ctx;
        menu_fill_ctx(&ctx);
        menu_item_t items[MENU_MAX_ROWS];
        m.title = menu.parent == MI_ROOT ? T(T_SETTINGS) : T(menu_label[menu.parent]);
        static char qdays[40];                              // "Выходные дни  Сб, Вс" (0.15.7)
        qdays[0] = 0;
        for (unsigned d = 0; d < 7u; ++d)
            if ((settings.quiet_off_days >> d) & 1u)
                snprintf(qdays + strlen(qdays), sizeof qdays - strlen(qdays), "%s%s", qdays[0] ? ", " : "", i18n_weekday((uint8_t)(d + 1u)));
        if (!qdays[0]) snprintf(qdays, sizeof qdays, "%s", T(T_OFF));
        m.count = menu_children(menu.parent, items, MENU_MAX_ROWS);
        m.selectable = true; m.selected = menu.cursor; m.editing = menu.mode == MENU_VALUE;
        for (unsigned i = 0; i < m.count; ++i) {
            int v = m.editing && i == menu.cursor ? menu.draft : ctx.value[items[i]];
            const menu_item_info_t *in = menu_info(items[i]);
            const char *val = in->kind == MK_CHOICE || in->kind == MK_RANGE || items[i] == MI_BT_SPEAKER || items[i] == MI_BT_CONNECT ?
                              menu_value_text(items[i], v, values[i], sizeof values[i]) :
                              in->kind == MK_SUB || in->kind == MK_INFO ? ">" : "";
            if (items[i] == MI_QUIET_DAYS) val = qdays;
            const char *label = items[i] >= MI_QD_1 && items[i] <= MI_QD_7 ? i18n_weekday_full((uint8_t)(items[i] - MI_QD_1 + 1)) : T(menu_label[items[i]]);
            m.rows[i] = (ui_menu_row_t){label, val};
        }
    }
    m.hint = hint ? hint : T(menu.mode == MENU_VALUE ? T_HINT_CANCEL : T_HINT_BACK);
    m.hint_strong = strong;
    ui_menu(&m);
}

static void menu_input(const input_event_t *e) {
    menu_ctx_t ctx;
    menu_fill_ctx(&ctx);
    ui_menu_row_t rows[MENU_MAX_ROWS];
    if (menu.mode == MENU_INFO) ctx.info_lines = menu_info_rows(menu.open, rows);
    if (e->type == INPUT_TURN) { if (e->key == KEY_TIMER_ENC) menu_handle(menu_rotate(&menu, e->steps, &ctx)); return; }
    if (e->type != INPUT_RELEASE) return;
    menu_hint = NULL;
    if (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS) menu_handle(menu_press(&menu, &ctx));
    else if (e->key == KEY_MINUS) menu_handle(menu_back(&menu));
    else if (e->key == KEY_ALARM || e->key == KEY_MODE) {   // straight back to the clock
        menu_result_t r = menu_leave(&menu);
        if (r.kind == MENU_R_REVERT) menu_handle(r);
        menu_exit();
    }
}

#ifdef G2_ENABLE_BT
// ---- Bluetooth speakers (0.9.0, from G1; menu 0.9.1) ------------------------------------------------
// BTstack is not thread-safe and runs in the async context's background interrupt: calls that change its
// state take the (recursive) async context lock first, as in G1.
static async_context_t *bt_lock(void) {
    async_context_t *c = radio_ok ? cyw43_arch_async_context() : NULL;
    if (c) async_context_acquire_lock_blocking(c);
    return c;
}
static void bt_unlock(async_context_t *c) { if (c) async_context_release_lock(c); }

// Start-up (0.12.6): the radio is shared, and calling the saved speaker (paging) while the clock joins
// the home network made the first join attempts fail (Wi-Fi on the 3rd attempt). The speaker waits until
// the home network is ready, the clock opens its own network, BT_HOLD_MAX_MS pass, or the user acts on
// Bluetooth. Uses the common clock_a2dp_boot_hold (G1 holds it only while its settings load).
#define BT_HOLD_MAX_MS 40000u
static bool bt_held;
static void bt_hold_end(const char *why) {
    if (!bt_held) return;
    bt_held = false;
    async_context_t *c = bt_lock(); clock_a2dp_boot_hold(false); bt_unlock(c);
    printf("[BT] start hold released after %.1f s (%s)%s\n", to_ms_since_boot(get_absolute_time()) / 1000.0, why,
           settings.bt_auto && settings.bt_addr[0] ? ": calling the saved speaker" : "");
}
static void bt_hold_service(uint64_t now) {
    if (!bt_held) return;
    if (net.direct) bt_hold_end("clock's own network");
    else if (net.off) bt_hold_end("Wi-Fi off");                   // 0.13.2: nothing to wait for
    else if (network_time_home_status(now).state == NETWORK_HOME_READY) bt_hold_end("home network ready");
    else if (now >= BT_HOLD_MAX_MS) bt_hold_end("no home network yet");
}

static bool bt_command(const char *line, const char *arg) {
    if (strncmp(line, "bt-", 3)) return false;
    if (!radio_ok) { puts("[BT] radio not ready"); return true; }
    bt_hold_end("USB command");
    async_context_t *c;
    if (!strcmp(line, "bt-scan")) {
        c = bt_lock(); bool ok = clock_a2dp_scan_start(); bt_unlock(c);
        puts(ok ? "[BT-SCAN] started; `bt-devices` after about 10 s" : "[BT-SCAN] not ready or already running");
    } else if (!strcmp(line, "bt-devices")) {
        c = bt_lock();
        unsigned n = clock_a2dp_scan_count();
        printf("[BT-SCAN] %u device(s)%s\n", n, clock_a2dp_scan_active() ? ", still scanning" : "");
        for (unsigned i = 0; i < n; ++i) {
            clock_bt_device_t d;
            if (clock_a2dp_scan_get(i, &d)) printf("  %u %s %s %d dBm%s\n", i + 1, d.address, d.name, (int)d.rssi,
                                                 clock_a2dp_has_link_key(d.address) ? " (paired)" : "");
        }
        bt_unlock(c);
    } else if (!strcmp(line, "bt-use") && arg) {        // bt-use N (from bt-devices) or bt-use MAC
        char addr[18] = "";
        unsigned n = 0;
        c = bt_lock();
        if (strlen(arg) == 17) snprintf(addr, sizeof addr, "%s", arg);
        else if (sscanf(arg, "%u", &n) == 1 && n >= 1) { clock_bt_device_t d; if (clock_a2dp_scan_get(n - 1, &d)) snprintf(addr, sizeof addr, "%s", d.address); }
        bool ok = addr[0] && clock_a2dp_select_target(addr);
        bt_unlock(c);
        printf("[BT] %s %s\n", ok ? "connecting to" : "cannot use", addr[0] ? addr : arg);
    } else if (!strcmp(line, "bt-disconnect")) {
        c = bt_lock(); clock_a2dp_disconnect(); bt_unlock(c);
        puts("[BT] disconnected (pairing kept)");
    } else if (!strcmp(line, "bt-forget") && arg) {
        c = bt_lock(); bool ok = clock_a2dp_forget(arg); bt_unlock(c);
        printf("[BT] forget %s: %s\n", arg, ok ? "done" : "not known");
    } else if (!strcmp(line, "bt-vol") && arg) {          // 0..30, AVRCP absolute volume or PCM gain
        int v = atoi(arg);
        c = bt_lock(); clock_a2dp_set_volume((uint8_t)(v < 0 ? 0 : v > 30 ? 30 : v)); bt_unlock(c);
    } else if (!strcmp(line, "bt-tone")) {
        c = bt_lock(); bool ok = clock_a2dp_play_tone(); bt_unlock(c);
        puts(ok ? "[BT] test tone" : "[BT] no stream for the test tone");
    } else if (!strcmp(line, "bt-stop")) {
        c = bt_lock(); clock_a2dp_stop_tone(); bt_unlock(c);
    } else if (!strcmp(line, "bt-idle")) {        // bt-idle on|off: stop sending silence to an idle speaker (0.9.8, test)
        if (arg) clock_a2dp_set_idle_pause(!strcmp(arg, "on"));
        printf("[BT] idle pause %s\n", arg ? arg : "(on|off)");
    } else if (!strcmp(line, "bt-route")) {    // bt-route on|off: every sound to the speaker (test; the menu routes per event)
        if (arg) player_force_bt(!strcmp(arg, "on"));
        printf("[BT] every sound to the speaker: %s (speaker %s)\n", player_forced_bt() ? "on" : "off",
               player_bt_ready() ? "streaming at 44.1 kHz" : "not ready");
    } else if (!strcmp(line, "bt-status")) {
        clock_a2dp_diag_t d;
        c = bt_lock(); clock_a2dp_print_status(); clock_a2dp_diagnostics(&d); bt_unlock(c);
        printf("[BT] target %s, stream %s %lu Hz, volume %u/30 (%s), route %s, now %s\n", clock_a2dp_target(),
               clock_a2dp_stream_active() ? "active" : "inactive", (unsigned long)clock_a2dp_current_rate(), clock_a2dp_volume(),
               clock_a2dp_pcm_volume_fallback() ? "PCM" : "AVRCP", player_forced_bt() ? "all forced" : "per event",
               player_on_bt() ? "on the speaker" : "amplifier/idle");
        printf("[BT] saved speaker %s (%s), auto %s, volume %u/30, routes music %s chime %s alarm %s timer %s\n",
               settings.bt_addr[0] ? settings.bt_addr : "-", settings.bt_name, settings.bt_auto ? "on" : "off",
               settings.bt_volume, settings.bt_route[0] ? "speaker" : "clock", settings.bt_route[1] ? "speaker" : "clock",
               settings.bt_route[2] ? "speaker" : "clock", settings.bt_route[3] ? "speaker" : "clock");
        for (unsigned i = 0; i < 3u; ++i)
            if (settings.bt_saved[i].addr[0]) printf("[BT] also saved %u: %s (%s)\n", i + 1, settings.bt_saved[i].addr, settings.bt_saved[i].name);
        printf("[BT] sender: sent %lu, late %lu, max gap %lu ms, trimmed %lu ms; ring %lu/%u frames, underruns %lu\n",
               (unsigned long)d.sent, (unsigned long)d.late, (unsigned long)d.gap_max_ms, (unsigned long)d.trimmed_ms,
               (unsigned long)clock_pcm_ring_available(), CLOCK_PCM_RING_FRAMES, (unsigned long)clock_pcm_ring_underruns());
    } else if (!strcmp(line, "bt-frames") && arg) {
        c = bt_lock(); clock_a2dp_set_frames((unsigned)atoi(arg)); bt_unlock(c);
    } else if (!strcmp(line, "bt-bitpool") && arg) {
        c = bt_lock(); clock_a2dp_set_bitpool((unsigned)atoi(arg)); bt_unlock(c);
    } else puts("[BT] commands: bt-scan, bt-devices, bt-use N|MAC, bt-disconnect, bt-forget MAC, bt-vol 0-30, bt-tone, bt-stop,"
                " bt-route on|off, bt-status, bt-frames N, bt-bitpool N");
    return true;
}

// Menu side (0.9.1). The pairing keys stay in BTstack's own flash bank; the settings keep the chosen
// speaker, whether to connect it at start, its volume and the four routes.
static void bt_set_volume(uint8_t level) {
    if (!radio_ok) return;
    async_context_t *c = bt_lock(); clock_a2dp_set_volume(level); bt_unlock(c);
}
static unsigned bt_state(void) {
    if (!radio_ok || !settings.bt_addr[0]) return 0;
    async_context_t *c = bt_lock();
    bool streaming = clock_a2dp_stream_active(), target = clock_a2dp_target()[0] != 0;
    bt_unlock(c);
    return streaming ? 2u : target ? 1u : 0u;
}
// Saved speakers (0.9.4, as in G1): the current one (bt_addr/bt_name) and up to three more, last used
// first. Choosing another speaker moves the current one to the front of the others; a fifth pushes the
// oldest out of the list (its pairing stays in BTstack until "Забыть колонку" is used on it).
static void bt_save_choice(const char *addr, const char *name, bool autoconnect) {
    char a[18], n[32];
    snprintf(a, sizeof a, "%s", addr); snprintf(n, sizeof n, "%s", name);
    if (a[0] && settings.bt_addr[0] && strcmp(a, settings.bt_addr)) {
        unsigned k = 0;
        __typeof__(settings.bt_saved) keep;
        memset(keep, 0, sizeof keep);
        snprintf(keep[k].addr, sizeof keep[k].addr, "%s", settings.bt_addr);
        snprintf(keep[k].name, sizeof keep[k].name, "%.24s", settings.bt_name);
        ++k;
        for (unsigned i = 0; i < 3u && k < 3u; ++i)
            if (settings.bt_saved[i].addr[0] && strcmp(settings.bt_saved[i].addr, a) && strcmp(settings.bt_saved[i].addr, settings.bt_addr))
                keep[k++] = settings.bt_saved[i];
        memcpy(settings.bt_saved, keep, sizeof keep);
    } else if (a[0]) {
        for (unsigned i = 0; i < 3u; ++i)
            if (!strcmp(settings.bt_saved[i].addr, a)) memset(&settings.bt_saved[i], 0, sizeof settings.bt_saved[i]);
    }
    snprintf(settings.bt_addr, sizeof settings.bt_addr, "%s", a);
    snprintf(settings.bt_name, sizeof settings.bt_name, "%s", n);
    settings.bt_auto = autoconnect && a[0] ? 1 : 0;
    settings_save(&settings);
}

// The speaker list: the saved speakers first, then "Найти новые..." and, after it was chosen, the
// speakers the search finds (about 10 s). A search disconnects the current speaker (BTstack, as in G1),
// so it starts only on request (0.9.5; 0.9.4 searched on opening and left the speaker disconnected
// when the list was closed without a choice); closing the list then connects the saved speaker again.
#define BT_ROWS (5u + CLOCK_BT_MAX_DEVICES)
typedef struct { clock_bt_device_t d; uint8_t kind; } bt_row_t;   // kind: 2 current, 1 saved, 0 found, 3 search
static unsigned bt_rows(bt_row_t rows[BT_ROWS]) {           // call with the BT lock held
    unsigned n = 0;
    if (settings.bt_addr[0]) {
        memset(&rows[n], 0, sizeof rows[n]);
        snprintf(rows[n].d.address, sizeof rows[n].d.address, "%s", settings.bt_addr);
        snprintf(rows[n].d.name, sizeof rows[n].d.name, "%.24s", settings.bt_name);
        rows[n++].kind = 2;
    }
    for (unsigned i = 0; i < 3u; ++i) {
        if (!settings.bt_saved[i].addr[0]) continue;
        memset(&rows[n], 0, sizeof rows[n]);
        snprintf(rows[n].d.address, sizeof rows[n].d.address, "%s", settings.bt_saved[i].addr);
        snprintf(rows[n].d.name, sizeof rows[n].d.name, "%s", settings.bt_saved[i].name);
        rows[n++].kind = 1;
    }
    unsigned saved = n, found = clock_a2dp_scan_count();
    if (!clock_a2dp_scan_active()) { memset(&rows[n], 0, sizeof rows[n]); rows[n++].kind = 3; }
    for (unsigned i = 0; i < found && n < BT_ROWS; ++i) {
        clock_bt_device_t d;
        if (!clock_a2dp_scan_get(i, &d)) continue;
        bool dup = false;
        for (unsigned j = 0; j < saved; ++j)
            if (!strcasecmp(rows[j].d.address, d.address)) {
                dup = true;
                if (!rows[j].d.name[0]) snprintf(rows[j].d.name, sizeof rows[j].d.name, "%s", d.name);
            }
        if (!dup) { rows[n].d = d; rows[n++].kind = 0; }
    }
    return n;
}
static unsigned bt_cursor;
static uint64_t bt_list_until_ms;
static bool bt_searched;                        // a search ran since the list opened
static void bt_list_open(void) {
    if (!radio_ok) { menu_say(T_RADIO_OFF, true); feedback(false); return; }
    bt_cursor = 0; bt_searched = false;
    bt_list_until_ms = to_ms_since_boot(get_absolute_time()) + 60000u;
    screen = SCREEN_BT_LIST;
}
static void bt_list_close(bool to_menu) {
    async_context_t *c = bt_lock();
    clock_a2dp_scan_stop();
    if (bt_searched && settings.bt_auto && settings.bt_addr[0]) {   // the search dropped the speaker
        bool ok = clock_a2dp_select_target(settings.bt_addr);
        printf("[BT] list closed: %s %s again\n", ok ? "connecting" : "cannot connect", settings.bt_addr);
    }
    bt_unlock(c);
    bt_searched = false;
    if (to_menu) screen = SCREEN_MENU; else menu_exit();
}
static void bt_list_input(const input_event_t *e) {
    static bt_row_t rows[BT_ROWS];
    async_context_t *c = bt_lock(); unsigned n = bt_rows(rows); bt_unlock(c);
    bt_list_until_ms = to_ms_since_boot(get_absolute_time()) + 60000u;
    if (e->type == INPUT_TURN) {
        if (e->key == KEY_TIMER_ENC && n) bt_cursor = (unsigned)(((int)bt_cursor + e->steps % (int)n + (int)n) % (int)n);
        return;
    }
    if (e->type != INPUT_RELEASE) return;
    if (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS) {
        if (bt_cursor >= n) return;
        bt_hold_end("menu");
        if (rows[bt_cursor].kind == 3) {                          // "Найти новые..."
            c = bt_lock(); bool ok = clock_a2dp_scan_start(); bt_unlock(c);
            if (ok) bt_searched = true;
            printf("[BT-SCAN] %s from the menu\n", ok ? "started" : "already running or not ready");
            feedback(ok);
            return;
        }
        clock_bt_device_t d = rows[bt_cursor].d;
        c = bt_lock();
        bool ok = clock_a2dp_select_target(d.address);           // stops the search, connects (pairs if new)
        bt_unlock(c);
        if (ok) bt_save_choice(d.address, d.name, true);
        bt_searched = false;
        printf("[BT] menu: %s %s (%s)\n", ok ? "connecting to" : "cannot use", d.address, d.name);
        screen = SCREEN_MENU;
        menu_say(ok ? T_I_CONNECTING : T_BT_DISCONNECTED, true);
        feedback(ok);
    } else if (e->key == KEY_MINUS) bt_list_close(true);
    else if (e->key == KEY_MODE) bt_list_close(false);
}
static void bt_list_draw(void) {
    static bt_row_t rows[BT_ROWS];
    static char names[4][28];
    static const char *const marks[4] = {"", "+", "*", ""};
    ui_menu_t m;
    memset(&m, 0, sizeof m);
    m.title = T(T_BT_LIST);
    m.hint = T(T_HINT_BACK);
    async_context_t *c = bt_lock();
    unsigned n = bt_rows(rows);
    bool active = clock_a2dp_scan_active();
    bt_unlock(c);
    if (bt_cursor >= n) bt_cursor = n ? n - 1u : 0u;
    unsigned w0 = bt_cursor > 3u ? bt_cursor - 3u : 0u;
    for (unsigned r = 0; r < 4 && w0 + r < n; ++r) {
        const bt_row_t *x = &rows[w0 + r];
        snprintf(names[r], sizeof names[r], "%s", x->kind == 3 ? T(T_BT_FIND_NEW) : x->d.name[0] ? x->d.name : x->d.address);
        m.rows[r] = (ui_menu_row_t){names[r], marks[x->kind]};
        m.count = r + 1;
    }
    if (m.count) { m.selectable = true; m.selected = bt_cursor - w0; }
    else m.rows[m.count++] = (ui_menu_row_t){T(active ? T_BT_SEARCHING : T_BT_NOT_FOUND), ""};
    if (active) m.hint = T(T_BT_SEARCHING);
    ui_menu(&m);
}
static void bt_connect_toggle(void) {
    if (!settings.bt_addr[0]) { menu_say(T_BT_CHOOSE_FIRST, true); feedback(false); return; }
    if (!radio_ok) { menu_say(T_RADIO_OFF, true); feedback(false); return; }
    bt_hold_end("menu");
    async_context_t *c = bt_lock();
    bool on = clock_a2dp_target()[0] != 0;
    bool ok = true;
    if (on) clock_a2dp_disconnect(); else ok = clock_a2dp_select_target(settings.bt_addr);
    bt_unlock(c);
    if (ok) { settings.bt_auto = on ? 0 : 1; settings_save(&settings); }   // also decides the start
    printf("[BT] menu: %s %s\n", on ? "disconnect" : "connect", settings.bt_addr);
    menu_say(on ? T_BT_DISCONNECTED : T_I_CONNECTING, true);
    feedback(ok);
}
static void bt_forget(void) {
    if (!settings.bt_addr[0]) { menu_say(T_BT_CHOOSE_FIRST, true); feedback(false); return; }
    if (radio_ok) { async_context_t *c = bt_lock(); clock_a2dp_forget(settings.bt_addr); clock_a2dp_clear_target(); bt_unlock(c); }
    printf("[BT] menu: forget %s\n", settings.bt_addr);
    if (settings.bt_saved[0].addr[0]) {              // the last used of the others takes its place (not connected)
        snprintf(settings.bt_addr, sizeof settings.bt_addr, "%s", settings.bt_saved[0].addr);
        snprintf(settings.bt_name, sizeof settings.bt_name, "%s", settings.bt_saved[0].name);
        memmove(&settings.bt_saved[0], &settings.bt_saved[1], 2u * sizeof settings.bt_saved[0]);
        memset(&settings.bt_saved[2], 0, sizeof settings.bt_saved[2]);
        settings.bt_auto = 0;
        settings_save(&settings);
    } else bt_save_choice("", "", false);
    menu_say(T_BT_FORGOTTEN, true);
    feedback(true);
}
// The volume encoder (0.9.3, as in G1): while a sound plays on the speaker, or nothing plays and music
// goes to a connected speaker, a detent changes the speaker volume by 1 of 30; saved 3 s after the last turn.
static uint64_t bt_volume_save_ms;
static bool bt_volume_turn(int steps) {
    if (!radio_ok) return false;
    bool speaker = player_on_bt() || (!player_active() && settings.bt_route[BR_MUSIC] && player_bt_ready());
    if (!speaker) return false;
    int v = (int)settings.bt_volume + steps;
    settings.bt_volume = (uint8_t)(v < 0 ? 0 : v > 30 ? 30 : v);
    bt_set_volume(settings.bt_volume);
    static char value[12];
    snprintf(value, sizeof value, "%u / 30", settings.bt_volume);
    ui_overlay_level(T(T_BT_VOLUME), settings.bt_volume * 100 / 30, value, 1500);
    bt_volume_save_ms = to_ms_since_boot(get_absolute_time()) + 3000u;
    return true;
}

// Start: the saved speaker becomes the connect target (BTstack connects it as soon as it works); the
// saved volume is sent to the speaker whenever a stream begins (AVRCP or PCM gain).
static void bt_boot(void) {
    async_context_t *c = bt_lock();
    clock_a2dp_set_volume(settings.bt_volume);
    clock_a2dp_set_idle_pause(true);     // 0.9.8: no silence encoded and sent while the clock plays itself
    if (settings.bt_auto && settings.bt_addr[0]) {
        bool ok = clock_a2dp_select_target(settings.bt_addr);
        printf("[BT] saved speaker %s: %s\n", settings.bt_addr, ok ? "will connect" : "rejected");
    }
    bt_unlock(c);
}
static void bt_service(uint64_t now) {
    static bool streaming;
    static uint64_t next_ms;
    if (!radio_ok || now < next_ms) return;
    next_ms = now + 500u;
    bt_hold_service(now);
    async_context_t *c = bt_lock();
    bool s = clock_a2dp_stream_active();
    if (s && !streaming) clock_a2dp_set_volume(settings.bt_volume);
    bt_unlock(c);
    if (s != streaming) printf("[BT] speaker %s\n", s ? "connected: stream ready" : "disconnected");
    {   // spoken when the new state has held for 3 s, so a short drop and reconnect says nothing (0.13.9)
        static bool told, since_set;
        static uint64_t since;
        if (s != told) {
            if (!since_set) { since = now; since_set = true; }
            else if (now - since >= 3000u) {
                told = s; since_set = false;
                say_phrase(s ? "phrases/bt.connected.wav" : "phrases/bt.disconnected.wav", s ? "speaker connected" : "speaker disconnected", false);
            }
        } else since_set = false;
    }
    // 0.9.8: music routed to the speaker but playing on the clock (speaker was away, or another speaker
    // was chosen) moves to the speaker as soon as it streams, from the same place.
    if (s && !streaming && settings.bt_route[BR_MUSIC] && music_playing_now() && !player_paused() && !player_on_bt()) {
        music_interrupt("speaker");
        printf("[MUSIC-RESUME] moves to the speaker\n");
    }
    streaming = s;
    view.bt = (uint8_t)(settings.bt_addr[0] && (s || settings.bt_auto) ? (s ? 2 : 1) : 0);
    view.bt_name = settings.bt_name[0] ? settings.bt_name : settings.bt_addr;
    if (screen == SCREEN_BT_LIST && now >= bt_list_until_ms) bt_list_close(false);
    if (bt_volume_save_ms && now >= bt_volume_save_ms) {
        bt_volume_save_ms = 0; settings_save(&settings);
        printf("[BT] speaker volume %u/30 saved\n", settings.bt_volume);
    }
    bt_web_service();
}

// ---- Bluetooth on the phone page (0.12.0) -----------------------------------------------------------
static bool bt_web_searched;                    // a search from the page dropped the saved speaker
static void bt_web_service(void) {              // the search ended: connect the saved speaker again
    if (!bt_web_searched) return;
    async_context_t *c = bt_lock();
    bool active = clock_a2dp_scan_active();
    if (!active && settings.bt_auto && settings.bt_addr[0] && !clock_a2dp_target()[0]) clock_a2dp_select_target(settings.bt_addr);
    bt_unlock(c);
    if (!active) bt_web_searched = false;
}
static bool bt_web(const char *c) {             // "bt scan|stop|disconnect|connect ADDR|forget ADDR"
    if (!radio_ok) return false;
    bt_hold_end("phone page");
    char addr[18] = "";
    if (!strcmp(c, "bt scan")) {
        async_context_t *k = bt_lock(); bool ok = clock_a2dp_scan_start(); bt_unlock(k);
        if (ok) bt_web_searched = true;
        return ok;
    }
    if (!strcmp(c, "bt stop")) { async_context_t *k = bt_lock(); clock_a2dp_scan_stop(); bt_unlock(k); return true; }
    if (!strcmp(c, "bt disconnect")) {
        if (!settings.bt_addr[0]) return false;
        async_context_t *k = bt_lock(); clock_a2dp_disconnect(); bt_unlock(k);
        settings.bt_auto = 0; settings_save(&settings);
        return true;
    }
    if (sscanf(c, "bt connect %17s", addr) == 1) {
        char name[32] = "";
        if (!strcmp(addr, settings.bt_addr)) snprintf(name, sizeof name, "%s", settings.bt_name);
        for (unsigned i = 0; i < 3u; ++i) if (!strcmp(addr, settings.bt_saved[i].addr)) snprintf(name, sizeof name, "%s", settings.bt_saved[i].name);
        async_context_t *k = bt_lock();
        clock_bt_device_t d;
        for (unsigned i = 0, n = clock_a2dp_scan_count(); i < n; ++i)
            if (clock_a2dp_scan_get(i, &d) && !strcasecmp(d.address, addr) && d.name[0]) snprintf(name, sizeof name, "%s", d.name);
        bool ok = clock_a2dp_select_target(addr);
        bt_unlock(k);
        if (ok) bt_save_choice(addr, name, true);
        bt_web_searched = false;
        return ok;
    }
    if (sscanf(c, "bt forget %17s", addr) == 1) {
        if (!strcmp(addr, settings.bt_addr)) { bt_forget(); return true; }
        for (unsigned i = 0; i < 3u; ++i)
            if (!strcmp(addr, settings.bt_saved[i].addr)) {
                async_context_t *k = bt_lock(); clock_a2dp_forget(addr); bt_unlock(k);
                memmove(&settings.bt_saved[i], &settings.bt_saved[i + 1], (2u - i) * sizeof settings.bt_saved[0]);
                memset(&settings.bt_saved[2], 0, sizeof settings.bt_saved[2]);
                settings_save(&settings);
                return true;
            }
        return false;
    }
    return false;
}
static int bt_web_json(char *out, size_t cap) {  // the speakers for the settings JSON
    char a[40], n[64];
    int k = snprintf(out, cap, "{\"avail\":%s,", radio_ok ? "true" : "false");
    async_context_t *c = bt_lock();
    bool scan = clock_a2dp_scan_active();
    k += snprintf(out + k, cap - (size_t)k, "\"scan\":%s,\"auto\":%u,\"cur\":", scan ? "true" : "false", settings.bt_auto);
    if (settings.bt_addr[0]) {
        wd_json_str(a, sizeof a, settings.bt_addr); wd_json_str(n, sizeof n, settings.bt_name);
        k += snprintf(out + k, cap - (size_t)k, "{\"a\":%s,\"n\":%s}", a, n);
    } else k += snprintf(out + k, cap - (size_t)k, "null");
    k += snprintf(out + k, cap - (size_t)k, ",\"saved\":[");
    for (unsigned i = 0, first = 1; i < 3u; ++i) {
        if (!settings.bt_saved[i].addr[0]) continue;
        wd_json_str(a, sizeof a, settings.bt_saved[i].addr); wd_json_str(n, sizeof n, settings.bt_saved[i].name);
        k += snprintf(out + k, cap - (size_t)k, "%s{\"a\":%s,\"n\":%s}", first ? "" : ",", a, n);
        first = 0;
    }
    k += snprintf(out + k, cap - (size_t)k, "],\"found\":[");
    clock_bt_device_t d;
    for (unsigned i = 0, m = clock_a2dp_scan_count(); i < m && (size_t)k + 120u < cap; ++i) {
        if (!clock_a2dp_scan_get(i, &d)) continue;
        wd_json_str(a, sizeof a, d.address); wd_json_str(n, sizeof n, d.name);
        k += snprintf(out + k, cap - (size_t)k, "%s{\"a\":%s,\"n\":%s,\"k\":%s}", i ? "," : "", a, n,
                      clock_a2dp_has_link_key(d.address) ? "true" : "false");
    }
    bt_unlock(c);
    k += snprintf(out + k, cap - (size_t)k, "]}");
    return k;
}
#else
static bool bt_web(const char *c) { (void)c; return false; }
static int bt_web_json(char *out, size_t cap) { return snprintf(out, cap, "{\"avail\":false,\"scan\":false,\"auto\":0,\"cur\":null,\"saved\":[],\"found\":[]}"); }
static void bt_set_volume(uint8_t level) { (void)level; }
static unsigned bt_state(void) { return 0; }
static void bt_list_open(void) { menu_say(T_RADIO_OFF, true); feedback(false); }
static void bt_list_input(const input_event_t *e) { (void)e; }
static void bt_list_draw(void) {}
static void bt_connect_toggle(void) { bt_list_open(); }
static void bt_forget(void) { bt_list_open(); }
static void bt_service(uint64_t now) { (void)now; }
static bool bt_volume_turn(int steps) { (void)steps; return false; }
#endif

// ---- Network list (0.10.0): the saved home networks and "Директ". TIMER encoder chooses, its press or
// 5-SETTINGS takes it, 4-MINUS back to the menu, 3-MODE to the clock. New networks only on the page.
static unsigned net_cursor;
static unsigned net_rows(int map[4]) {                  // map: 0/1 home network, 2 direct, 3 off (0.13.1)
    unsigned n = 0;
    for (int i = 0; i < 2; ++i) if (net_saved((unsigned)i)) map[n++] = i;
    map[n++] = 2;
    map[n++] = 3;
    return n;
}
static void net_list_open(void) {
    if (!radio_ok) { menu_say(T_RADIO_OFF, true); feedback(false); return; }
    int map[4];
    unsigned n = net_rows(map);
    net_cursor = 0;
    for (unsigned i = 0; i < n; ++i)
        if (net.off ? map[i] == 3 : net.direct ? map[i] == 2 : map[i] == (int)settings.wifi_first) net_cursor = i;
    screen = SCREEN_NET_LIST;
}
static void net_list_input(const input_event_t *e) {
    int map[4];
    unsigned n = net_rows(map);
    if (e->type == INPUT_TURN) {
        if (e->key == KEY_TIMER_ENC) net_cursor = (unsigned)(((int)net_cursor + e->steps % (int)n + (int)n) % (int)n);
        return;
    }
    if (e->type != INPUT_RELEASE) return;
    uint64_t now = to_ms_since_boot(get_absolute_time());
    if (e->key == KEY_TIMER_ENC || e->key == KEY_SETTINGS) {
        int c = map[net_cursor < n ? net_cursor : n - 1u];
        if (c == 3) {
            settings.wifi_mode = 2; settings_save(&settings);
            if (!net.off) net_off();
            screen = SCREEN_MENU;
            menu_say(T_NET_OFF, true);
        } else if (c == 2) {
            settings.wifi_mode = 1; settings_save(&settings);
            if (!net.direct || net.auto_direct) net_direct(false, now);
            screen = SCREEN_MENU;
            ui_overlay(net.ap_ssid, settings.ap_password, 5000);     // name and password for the phone
        } else {
            settings.wifi_mode = 0; settings.wifi_first = (uint8_t)c; settings_save(&settings);
            net_home((unsigned)c, now);
            screen = SCREEN_MENU;
            menu_say(T_I_CONNECTING, true);
        }
        feedback(true);
    } else if (e->key == KEY_MINUS) screen = SCREEN_MENU;
    else if (e->key == KEY_MODE) menu_exit();
}
static void net_list_draw(void) {
    int map[4];
    unsigned n = net_rows(map);
    ui_menu_t m;
    memset(&m, 0, sizeof m);
    m.title = T(T_NET_LIST);
    m.hint = n == 2u ? T(T_NET_NONE) : T(T_HINT_BACK);
    for (unsigned i = 0; i < n; ++i) {
        bool cur = map[i] == 3 ? net.off : map[i] == 2 ? net.direct : !net.direct && !net.off && map[i] == (int)settings.wifi_first;
        m.rows[i] = (ui_menu_row_t){map[i] == 3 ? T(T_NET_OFF) : map[i] == 2 ? T(T_NET_DIRECT) : map[i] ? settings.wifi2_ssid : settings.wifi_ssid,
                                    cur ? "*" : ""};
    }
    m.count = n;
    m.selectable = true; m.selected = net_cursor < n ? net_cursor : 0;
    ui_menu(&m);
}

// ---- The clock on the phone page (0.11.0; G1 design and all fitting blocks 0.12.0) -----------------
// /api/clock: the live state every second. /api/settings: settings, alarms, birthdays, speakers and
// collections, published again when they change ("rev"). /api/tracks?c=N: the tracks of a collection.
// The page sends one command at a time; web_command() carries it out as if from the keys or the menu.
static uint32_t web_rev;                        // changes with the settings or the speaker list
static uint32_t web_hash(const void *p, size_t n) {
    const uint8_t *b = p; uint32_t h = 2166136261u;
    while (n--) { h ^= *b++; h *= 16777619u; }
    return h;
}
static uint64_t boot_ms;                        // uptime on the page: from the start of main()
static void quiet_press(void);
static uint32_t perf_loop_max_us;               // `perf` (0.13.4)
static uint64_t perf_since_ms;
// Parts of the main loop (0.13.5): the time of each part in this pass, the parts of the longest pass
// so far, and the longest single run of each part - to find what makes a long pass.
enum { PS_SERIAL, PS_INPUT, PS_PLAYER, PS_ALARMS, PS_TIMERS, PS_MUSIC, PS_CHIME, PS_SAY, PS_TEST, PS_BT, PS_NET,
       PS_WEB_CMD, PS_WEB_PUB, PS_SD_LOAD, PS_VOLUME, PS_NTP, PS_COLON, PS_FRAME, PS_COUNT };
static const char *const perf_part_name[PS_COUNT] = {"usb-commands", "keys", "player", "alarms", "timers", "music",
    "chime", "speech", "test", "bluetooth", "wifi", "page-command", "page-data", "card-index", "volume", "ntp",
    "colon", "frame"};
static uint64_t perf_pass_t0;                  // start of this pass; 0: the pass is not measured
static uint32_t perf_cur[PS_COUNT], perf_worst[PS_COUNT], perf_part_max[PS_COUNT];
#define PERF_PART(i, stmt) do { uint64_t t_ = time_us_64(); stmt; uint32_t d_ = (uint32_t)(time_us_64() - t_); \
    perf_cur[i] += d_; if (d_ > perf_part_max[i]) perf_part_max[i] = d_; } while (0)
// The result of the page's last numbered command (0.13.4, audit 4): 1 applied, 2 applied and saved
// (Flash verified), 3 applied but the save failed, 0 not carried out. Published in /api/clock "cmd".
static uint32_t web_cmd_id;
static int web_cmd_result = -1;
// A voice pack on the card, for the page's hint (checked once a minute, not while speaking).
// 0.13.7: never while a sound plays and at most every 10 min. The search through up to seven folders on
// the card takes ~150 ms on the shared 2 MHz bus; once a minute during music it was the cause of the
// clock output's underruns (perf of 0.13.6: page data "clock" 154 ms). A pack found by speech counts too.
static bool web_voice(uint64_t now) {
    static uint64_t at;
    static bool ok;
    if (say.base[0] && say_found_ms && now - say_found_ms < 600000u) return true;
    if (!player_active() && (!at || now - at >= 600000u)) { at = now; ok = sd_ok && say_find_voice(); }
    return ok;
}

static void web_publish(uint64_t now) {
    uint32_t out_rate = 0;                       // the speaker's rate, when that keeps the sound on the clock
    player_out_why_t out_why = player_out_why(&out_rate);
    static uint64_t next_ms;
    static char json[WD_CLOCK_JSON];
    const char *vc_json(void);
    if (!radio_ok || (now && now < next_ms)) return;
    if (!now) now = to_ms_since_boot(get_absolute_time());     // 0: at once (after a command)
    next_ms = now + 1000u;
    const ds1302_datetime_t *t = trusted_local();
    char clim[96] = "null", next[64] = "null", snooze[48] = "null", title[160], coll[100], bt[64];
    if (view.climate) {
        int k = snprintf(clim, sizeof clim, "{\"t\":%.1f,\"p\":%.0f,\"h\":", (double)view.celsius, (double)view.hpa);
        if (view.humidity_valid) snprintf(clim + k, sizeof clim - (size_t)k, "%.0f}", (double)view.humidity);
        else snprintf(clim + k, sizeof clim - (size_t)k, "null}");
    }
    ds1302_datetime_t nx;
    int na = t ? alarm_next_occurrence(settings.alarms, t, &nx) : -1;
    if (na >= 0) snprintf(next, sizeof next, "{\"n\":%d,\"at\":\"%04u-%02u-%02uT%02u:%02u\"}", na + 1, nx.year, nx.month, nx.day, nx.hour, nx.minute);
    int z = g2_alarms_next_snooze(&alarms);
    if (z >= 0) snprintf(snooze, sizeof snooze, "{\"n\":%d,\"at\":\"%02u:%02u\"}", z + 1, alarms.snooze[z].hour, alarms.snooze[z].minute);
    bool playing = music_playing_now() && !player_paused();
    wd_json_str(title, sizeof title, mp.on ? mp.title : "");
    wd_json_str(coll, sizeof coll, mp.on && mp.coll >= 0 ? lib_coll_name(&lib, (unsigned)mp.coll) : "");
    unsigned bts = bt_state();
    wd_json_str(bt, sizeof bt, bts ? (settings.bt_name[0] ? settings.bt_name : settings.bt_addr) : "");
    bool bt_scan = false;
#ifdef G2_ENABLE_BT
    { async_context_t *c = bt_lock(); bt_scan = clock_a2dp_scan_active(); bt_unlock(c); }
#endif
    network_reference_status_t ref = network_time_reference_status(now);
    static const char *const st[] = {"stopped", "running", "paused", "finished"};
    int f = finished_index();
    int n = snprintf(json, sizeof json,
                     "{\"time\":\"%02u:%02u:%02u\",\"date\":\"%04u-%02u-%02u\",\"wd\":%u,\"rtc\":%s,\"clim\":%s,\"ring\":%d,"
                     "\"snooze\":%s,\"next\":%s,\"quiet\":%s,\"tfin\":%d,\"timers\":[",
                     view.local.hour, view.local.minute, view.local.second, view.local.year, view.local.month, view.local.day,
                     view.local.weekday ? view.local.weekday : 1u, t ? "true" : "false", clim, alarms.ringing + 1, snooze, next,
                     quiet_active(&quiet) ? "true" : "false", f + 1);
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i)
        n += snprintf(json + n, sizeof json - (size_t)n, "%s{\"state\":\"%s\",\"left\":%lu,\"dur\":%lu}", i ? "," : "",
                      st[timers[i].state], (unsigned long)g2_timer_remaining_s(&timers[i], now), (unsigned long)timers[i].duration_s);
    n += snprintf(json + n, sizeof json - (size_t)n,
                  "],\"music\":{\"on\":%s,\"playing\":%s,\"title\":%s,\"coll\":%s,\"pos\":%u,\"count\":%u,\"out\":\"%s\","
                  "\"sleep\":%u,\"sleep_preset\":%u},\"vol\":%u,\"bt\":{\"st\":%u,\"name\":%s,\"vol\":%u},\"bt_scan\":%s,"
                  "\"direct\":%s,\"ntp\":%s,\"up\":%lu,\"rev\":%lu,\"check\":%d,\"demo\":%d,%s\"say\":%s,\"voice\":%s,\"cmd\":[%lu,%d],\"audio\":{\"out\":\"%s\",\"why\":\"%s\",\"rate\":%lu},\"fw\":\"%s %s %s\"}",
                  mp.on ? "true" : "false", playing ? "true" : "false", title, coll, mp.play.pos + 1u, mp.play.count,
                  music_playing_now() ? (player_on_bt() ? "speaker" : "clock") : "",
                  mp.on ? music_sleep_minutes(&mp.sleep, now) : 0u,
                  mp.on && mp.sleep.preset < 5u ? (const unsigned[]){0u, 15u, 30u, 60u, 90u}[mp.sleep.preset] : 0u,   // minutes (0.12.2)
                  settings.volume, bts, bt, settings.bt_volume, bt_scan ? "true" : "false",
                  net.direct ? "true" : "false", ref.synced ? "true" : "false", (unsigned long)((now - boot_ms) / 1000u),
                  (unsigned long)web_rev, screen == SCREEN_TEST ? (int)test.kind + 1 : 0,
                  screen == SCREEN_TEST && test.kind == TEST_VOICE && demo_scene >= 0 ? demo_scene + 1 : 0, vc_json(), say.on ? "true" : "false", web_voice(now) ? "true" : "false",
                  (unsigned long)web_cmd_id, web_cmd_result,
                  !player_active() ? "" : player_on_bt() ? "speaker" : "clock",
                  !player_active() ? "" : (const char *const[]){"route", "speaker", "no_speaker", "stalled", "rate"}[out_why],
                  (unsigned long)out_rate,
                  G2_FIRMWARE_VERSION, __DATE__, __TIME__);   // the page reloads itself when this changes (0.12.5)
    if (n > 0 && (size_t)n < sizeof json) wd_publish_clock(json);
}

// Settings values by the names the page uses (menu units where the clock menu has the setting).
typedef struct { const char *name; menu_item_t item; } web_key_t;
static const web_key_t web_keys[] = {
    {"lang", MI_LANGUAGE}, {"face", MI_FACE}, {"font", MI_FONT}, {"bright", MI_BRIGHTNESS}, {"bright_night", MI_BRIGHTNESS_NIGHT},
    {"flip", MI_FLIP}, {"shift", MI_SHIFT}, {"led", MI_LED_BRIGHTNESS}, {"led_night", MI_LED_NIGHT},
    {"led_from", MI_LED_NIGHT_FROM}, {"led_to", MI_LED_NIGHT_TO},
    {"quiet_on", MI_QUIET_ON}, {"quiet_start", MI_QUIET_START}, {"quiet_end", MI_QUIET_END},
    {"quiet_off_start", MI_QUIET_OFF_START}, {"quiet_off_end", MI_QUIET_OFF_END}, {"qd1", MI_QD_1}, {"qd2", MI_QD_2},
    {"qd3", MI_QD_3}, {"qd4", MI_QD_4}, {"qd5", MI_QD_5}, {"qd6", MI_QD_6}, {"qd7", MI_QD_7},
    {"qa_alarm", MI_QA_ALARM}, {"qa_timer", MI_QA_TIMER}, {"qa_chime", MI_QA_CHIME}, {"qa_half", MI_QA_HALF},
    {"qa_birthday", MI_QA_BIRTHDAY}, {"chime", MI_CHIME}, {"chime_melody", MI_CHIME_MELODY}, {"half", MI_HALF},
    {"chime_vol", MI_CHIME_VOLUME}, {"voice", MI_VOICE}, {"exact", MI_EXACT}, {"bt_vol", MI_BT_VOLUME}, {"r_music", MI_BT_R_MUSIC}, {"r_chime", MI_BT_R_CHIME},
    {"r_alarm", MI_BT_R_ALARM}, {"r_timer", MI_BT_R_TIMER},
};
static void web_publish_settings(uint64_t now) {
    static uint64_t next_ms;
    static uint32_t published = 0xFFFFFFFFu;
    static char json[WD_SETTINGS_JSON];
    if (!radio_ok || now < next_ms) return;
    next_ms = now + 1000u;
    char bt[1400];
    int bn = bt_web_json(bt, sizeof bt);
    uint32_t rev = web_hash(&settings, sizeof settings) ^ web_hash(bt, (size_t)(bn > 0 ? bn : 0)) ^ lib.ntrack * 2654435761u;
    web_rev = rev;
    if (rev == published) return;
    menu_ctx_t c;
    menu_fill_ctx(&c);
    int n = snprintf(json, sizeof json, "{\"rev\":%lu,\"model\":\"%s\",\"version\":\"%s\",\"build\":\"%s\",\"card\":%s,\"tracks\":%u,"
                     "\"sensor\":%s,\"coll\":%d,\"v\":{\"vol\":%u,\"alarm_vol\":%u,\"alarm_ramp\":%u,\"music_mode\":%u",
                     (unsigned long)rev, CLOCK_DEVICE_MODEL, G2_FIRMWARE_VERSION, __DATE__, sd_ok ? "true" : "false", lib.ntrack,
                     bme280_present() ? "true" : "false",
                     settings.music_coll_id ? lib_find_coll_id(&lib, settings.music_coll_id) : -1,
                     settings.volume, settings.alarm_volume, settings.alarm_ramp, settings.music_mode);
    for (unsigned i = 0; i < COUNT_OF(web_keys); ++i)
        n += snprintf(json + n, sizeof json - (size_t)n, ",\"%s\":%d", web_keys[i].name, c.value[web_keys[i].item]);
    n += snprintf(json + n, sizeof json - (size_t)n, "},\"alarms\":[");
    for (unsigned i = 0; i < CLOCK_ALARM_COUNT; ++i) {
        const alarm_entry_t *a = &settings.alarms[i];
        int t = track_of_id(settings.alarm_track_id[i]);
        char tn[140] = "\"\"";
        if (t >= 0) { char title[100]; lib_track_title(&lib, (unsigned)t, title, sizeof title); wd_json_str(tn, sizeof tn, title); }
        char nm[80];
        wd_json_str(nm, sizeof nm, settings.alarm_name[i]);
        n += snprintf(json + n, sizeof json - (size_t)n, "%s{\"en\":%d,\"h\":%u,\"m\":%u,\"days\":%u,\"sound\":%u,\"track\":%d,"
                      "\"coll\":%d,\"tname\":%s,\"name\":%s}", i ? "," : "", a->enabled ? 1 : 0, a->hour, a->minute, a->weekdays,
                      (unsigned)a->sound, t + 1, t >= 0 ? (int)lib_track_coll(&lib, (unsigned)t) : -1, tn, nm);
    }
    n += snprintf(json + n, sizeof json - (size_t)n, "],\"bdays\":[");
    for (unsigned i = 0; i < CLOCK_BIRTHDAY_COUNT; ++i) {
        const birthday_t *b = &settings.birthdays[i];
        char nm[80];
        wd_json_str(nm, sizeof nm, settings.birthday_name[i]);
        n += snprintf(json + n, sizeof json - (size_t)n, "%s{\"en\":%d,\"d\":%u,\"mo\":%u,\"y\":%u,\"h\":%u,\"m\":%u,\"name\":%s}",
                      i ? "," : "", b->enabled ? 1 : 0, b->day, b->month, b->birth_year, b->hour, b->minute, nm);
    }
    n += snprintf(json + n, sizeof json - (size_t)n, "],\"colls\":[");
    for (unsigned i = 0, first = 1; i < lib.ncoll && (size_t)n + 200u < sizeof json - (size_t)bn; ++i) {
        if (!lib.coll[i].count) continue;
        char cn[120];
        wd_json_str(cn, sizeof cn, lib_coll_name(&lib, i));
        n += snprintf(json + n, sizeof json - (size_t)n, "%s{\"i\":%u,\"name\":%s,\"n\":%u}", first ? "" : ",", i, cn, lib.coll[i].count);
        first = 0;
    }
    n += snprintf(json + n, sizeof json - (size_t)n, "],\"bt\":%s}", bt);
    if (n > 0 && (size_t)n < sizeof json && wd_publish_settings(json)) published = rev;
}
static void web_publish_tracks(void) {
    static char json[WD_TRACKS_JSON];
    int coll = radio_ok ? wd_tracks_wanted() : -2;
    if (coll < -1 || coll >= (int)lib.ncoll) return;
    unsigned first, count;
    lib_range(&lib, coll, &first, &count);
    int n = snprintf(json, sizeof json, "{\"c\":%d,\"tracks\":[", coll);
    unsigned i = 0;
    for (; i < count && (size_t)n + 200u < sizeof json; ++i) {
        char title[100], tq[140];
        lib_track_title(&lib, first + i, title, sizeof title);
        wd_json_str(tq, sizeof tq, title);
        n += snprintf(json + n, sizeof json - (size_t)n, "%s{\"t\":%u,\"n\":%s}", i ? "," : "", first + i + 1u, tq);
    }
    n += snprintf(json + n, sizeof json - (size_t)n, "],\"more\":%u}", count - i);
    wd_publish_tracks(coll, json);
}

static bool web_set(const char *name, int v) {
    if (!strcmp(name, "vol")) { if (v < 0 || v > 100) return false; settings.volume = (uint8_t)v; audio_out_volume(settings.volume); settings_save(&settings); return true; }
    if (!strcmp(name, "alarm_vol")) { if (v < 0 || v > 100) return false; settings.alarm_volume = (uint8_t)v; settings_save(&settings); return true; }
    if (!strcmp(name, "alarm_ramp")) { settings.alarm_ramp = v ? 1 : 0; settings_save(&settings); return true; }
    if (!strcmp(name, "music_mode")) {
        if (v < 0 || v > 2) return false;
        settings.music_mode = (uint8_t)v; mp.play.mode = (lib_mode_t)v; settings_save(&settings); return true;
    }
    for (unsigned i = 0; i < COUNT_OF(web_keys); ++i) {
        if (strcmp(name, web_keys[i].name)) continue;
        const menu_item_info_t *in = menu_info(web_keys[i].item);
        if (!in || v < in->min || v > in->max) return false;
        menu_handle((menu_result_t){.kind = MENU_R_COMMIT, .item = web_keys[i].item, .value = v});   // as the menu saves it
        return true;
    }
    return false;
}

static void web_command_run(char *c, uint32_t id);
static void web_command(void) {
    char c[WD_COMMAND];
    uint32_t id = 0;
    if (!radio_ok || !wd_take_command(c, sizeof c, &id)) return;
    web_command_run(c, id);
}
static void web_command_run_inner(char *c, uint32_t id);
static void web_command_run(char *c, uint32_t id) {
    char text[40];
    snprintf(text, sizeof text, "%.39s", c);            // the command may cut its own text while parsing
    uint64_t t0 = time_us_64();
    web_command_run_inner(c, id);
    uint32_t us = (uint32_t)(time_us_64() - t0);
    if (us > perf_cmd_max_us) { perf_cmd_max_us = us; snprintf(perf_cmd_slowest, sizeof perf_cmd_slowest, "%s", text); }
}
static bool vc_page(const char *c);
static void web_command_run_inner(char *c, uint32_t id) {
    uint32_t saves0, failed0, max_us;
    settings_save_stats(&saves0, &failed0, &max_us);
    uint64_t now = to_ms_since_boot(get_absolute_time());
    unsigned n = 0, v = 0, a[8];
    int iv = 0;
    char what[16] = "", what2[92] = "";
    bool ok = true;
    printf("[WEB] %s\n", c);
    last_input_ms = now;
    if (sscanf(c, "timer %u %15s %u", &n, what, &v) >= 2 && n >= 1 && n <= G2_TIMER_COUNT) {
        g2_timer_t *tm = &timers[n - 1];
        // explicit target states from the page (0.13.2): a repeated or late command changes nothing
        if (!strcmp(what, "start")) ok = tm->state == G2_TIMER_RUNNING || g2_timer_toggle(tm, now);
        else if (!strcmp(what, "pause")) ok = tm->state != G2_TIMER_RUNNING || g2_timer_pause(tm, now);
        else if (!strcmp(what, "toggle")) ok = g2_timer_toggle(tm, now);
        else if (!strcmp(what, "reset")) g2_timer_reset(tm);
        else if (!strcmp(what, "set")) {
            if (tm->state == G2_TIMER_FINISHED) g2_timer_acknowledge(tm);
            if (tm->state != G2_TIMER_STOPPED) g2_timer_reset(tm);
            ok = g2_timer_set_duration(tm, v);
            if (ok) { settings.timer_s[n - 1] = v; settings_save(&settings); }
        } else ok = false;
        selected = n - 1;
    } else if (!strcmp(c, "say time")) ok = say_time();          // "Сказать" (0.13.0)
    else if (!strcmp(c, "say date")) ok = say_date();
    else if (!strcmp(c, "say alarm")) ok = say_next_alarm();
    else if (!strcmp(c, "say timer")) ok = say_timers();
    else if (!strcmp(c, "timer ack")) {
        int f = finished_index();
        if (f >= 0) { g2_timer_acknowledge(&timers[f]); if (finished_index() < 0 && alert_owner) { player_stop(); alert_owner = false; } }
        else ok = false;
    } else if (!strcmp(c, "alarm stop")) {
        if (alarms.ringing < 0) ok = false; else { g2_alarms_stop(&alarms); player_stop(); }
    } else if (!strcmp(c, "alarm snooze")) {
        if (alarms.ringing < 0) ok = false; else { g2_alarms_snooze(&alarms, now, trusted_local()); player_stop(); }
    } else if (sscanf(c, "alarm %u %u %u %u %u %u %u", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6]) == 7) {
        // alarm N EN HH MM DAYS SOUND TRACK (TRACK: library position 1.., 0 none)
        unsigned i = a[0] - 1u;
        if (a[0] < 1 || a[0] > CLOCK_ALARM_COUNT || a[2] > 23 || a[3] > 59 || !a[4] || a[4] > 127 || a[5] > 2 || a[6] > lib.ntrack ||
            (a[5] == ALARM_SOUND_MUSIC && !a[6])) ok = false;
        else {
            alarm_entry_t e = settings.alarms[i];
            e.enabled = a[1] != 0; e.hour = (uint8_t)a[2]; e.minute = (uint8_t)a[3]; e.weekdays = (uint8_t)a[4];
            e.sound = (alarm_sound_t)a[5];
            if (a[6]) { e.track = (uint8_t)((a[6] - 1u) % 255u + 1u); settings.alarm_track_id[i] = lib_track_id(&lib, a[6] - 1u); }
            save_alarm(i, &e);
        }
    } else if (sscanf(c, "bday %u %u %u %u %u %u %u", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6]) == 7) {
        // bday N EN DD MM YYYY HH MM (YYYY 0: no year)
        if (a[0] < 1 || a[0] > CLOCK_BIRTHDAY_COUNT || a[5] > 23 || a[6] > 59) ok = false;
        else {
            birthday_t b = {.enabled = a[1] != 0, .month = (uint8_t)a[3], .day = (uint8_t)a[2], .hour = (uint8_t)a[5],
                            .minute = (uint8_t)a[6], .last_year = 0, .birth_year = (uint16_t)a[4]};
            const birthday_t *old = &settings.birthdays[a[0] - 1];
            if (old->month == b.month && old->day == b.day) b.last_year = old->last_year;   // already played this year
            ok = birthday_valid(&b);
            if (ok) { settings.birthdays[a[0] - 1] = b; settings_save(&settings); }
        }
    } else if (sscanf(c, "time %u %u %u %u %u %u", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 6) {
        ds1302_datetime_t t = {(uint16_t)a[0], (uint8_t)a[1], (uint8_t)a[2], 0, (uint8_t)a[3], (uint8_t)a[4], (uint8_t)a[5]};
        ok = a[0] >= 2000 && a[0] <= 2099 && a[1] >= 1 && a[1] <= 12 && a[2] >= 1 && a[2] <= 31 && a[3] < 24 && a[4] < 60 && a[5] < 60 &&
             clock_berlin_local_valid(&t) && rtc_write_local(&t);
        if (ok) { network_time_manual_adjusted(); printf("[RTC] set from the page to %04u-%02u-%02u %02u:%02u:%02u\n", a[0], a[1], a[2], a[3], a[4], a[5]); }
    } else if (!strcmp(c, "ntp")) {
        ok = network_time_home_status(now).state == NETWORK_HOME_READY;
        if (ok) network_time_request();
    } else if (!strncmp(c, "music ", 6)) {
        const char *m = c + 6;
        if (!strcmp(m, "open")) music_open();
        else if (!strcmp(m, "toggle")) { if (mp.on) music_toggle_pause(); else music_open(); }
        else if (!strcmp(m, "play")) {                // explicit states (0.13.2)
            if (!mp.on) music_open();
            else if (mp.restart || !music_playing_now() || player_paused()) music_toggle_pause();
        } else if (!strcmp(m, "pause")) { if (mp.on && !mp.restart && music_playing_now() && !player_paused()) music_toggle_pause(); }
        else if (!strcmp(m, "next")) music_step(1);
        else if (!strcmp(m, "prev")) music_step(-1);
        else if (!strcmp(m, "close")) music_close();
        else if (sscanf(m, "sleep %u", &v) == 1) ok = mp.on && music_sleep_set(&mp.sleep, v, now);
        else if (sscanf(m, "coll %d", &iv) == 1 && iv >= -1 && iv < (int)lib.ncoll) {
            settings.music_coll_id = iv >= 0 ? lib_coll_id(&lib, (unsigned)iv) : 0;
            settings_save(&settings);
            if (mp.on) { music_select(iv); if (!audio_reserved()) music_play_current(); }
        } else ok = false;
    } else if (!strncmp(c, "vc ", 3)) {                         // voice commands from the page (0.15.4)
        ok = vc_page(c);
    } else if (sscanf(c, "demo %u", &n) == 1) {                // Голос и сигналы from the page (0.15.3)
        if (n < 1 || n > DS_COUNT) ok = false;
        else { if (screen != SCREEN_TEST || test.kind != TEST_VOICE) test_start(TEST_VOICE); demo_play(n - 1u); }
    } else if (!strcmp(c, "demo stop")) {
        if (screen == SCREEN_TEST && test.kind == TEST_VOICE) demo_stop();
    } else if (sscanf(c, "check %15s", what) == 1) {            // the clock's Check tests from the page (0.12.1)
        static const char *const kinds[] = {"display", "keys", "leds", "sound", "card", "sensors", "voice", "mic"};
        int k = -1;
        for (unsigned i = 0; i < COUNT_OF(kinds); ++i) if (!strcmp(what, kinds[i])) k = (int)i;
        if (k >= 0) test_start((test_kind_t)k);
        else if (!strcmp(what, "next") && screen == SCREEN_TEST)
            test_input(&(input_event_t){.type = INPUT_RELEASE, .key = KEY_SETTINGS});
        else if (!strcmp(what, "stop") && screen == SCREEN_TEST) { test_stop(); menu_exit(); }
        else ok = false;
    } else if (sscanf(c, "aname %u %90s", &n, what2) == 2 || sscanf(c, "bname %u %90s", &n, what2) == 2) {
        // names (0.12.3): "aname N HEX" / "bname N HEX", "-" clears; up to 31 bytes of UTF-8
        bool alarm = c[0] == 'a';
        char *dst = alarm ? (n >= 1 && n <= CLOCK_ALARM_COUNT ? settings.alarm_name[n - 1] : NULL)
                          : (n >= 1 && n <= CLOCK_BIRTHDAY_COUNT ? settings.birthday_name[n - 1] : NULL);
        char text[32] = "";
        ok = dst && (!strcmp(what2, "-") || wd_hex_text(what2, text, 31));
        if (ok) { memcpy(dst, text, 32); settings_save(&settings); }
    } else if (!strcmp(c, "quiet toggle")) quiet_press();
    else if (!strcmp(c, "quiet on") || !strcmp(c, "quiet off")) {     // explicit states (0.13.2)
        if (quiet_active(&quiet) != !strcmp(c, "quiet on")) quiet_press();
    }
    else if (!strncmp(c, "bt ", 3)) ok = bt_web(c);
    else if (!strcmp(c, "net direct")) {
        settings.wifi_mode = 1; settings_save(&settings);
        if (!net.direct || net.auto_direct) net_direct(false, now);
    } else if (!strcmp(c, "net off")) {             // 0.13.1: the page is lost after this
        settings.wifi_mode = 2; settings_save(&settings);
        if (!net.off) net_off();
    } else if (!strncmp(c, "net home", 8)) {
        unsigned first = atoi(c + 8) == 2 && net_saved(1) ? 1u : atoi(c + 8) == 1 ? 0u : settings.wifi_first;
        ok = net_any();
        if (ok) { settings.wifi_mode = 0; settings.wifi_first = (uint8_t)first; settings_save(&settings); net_home(first, now); }
    } else if (sscanf(c, "set %15s %d", what, &iv) == 2) ok = web_set(what, iv);
    else ok = false;
    if (!ok) printf("[WEB] refused: %s\n", c);
    uint32_t saves1, failed1;
    settings_save_stats(&saves1, &failed1, &max_us);
    web_cmd_id = id;
    web_cmd_result = !ok ? 0 : failed1 != failed0 ? 3 : saves1 != saves0 ? 2 : 1;
    web_publish(0);                                  // the page sees the result at once
}


// Quiet mode on/off: the volume knob press, and the page's Sound button (0.12.0).
static void quiet_press(void) {
    static bool paused_by_quiet;                   // music paused by this press resumes with the next (0.8.2)
    bool on = quiet_toggle(&quiet);
    if (on && music_playing_now() && !player_paused()) { player_pause(); mp.paused = true; paused_by_quiet = true; }
    else if (!on && paused_by_quiet && music_playing_now() && player_paused()) { player_resume(); mp.paused = false; }
    else if (!on && paused_by_quiet && mp.on && mr.pending && !player_active() && !audio_reserved())
        music_play_current();                      // the chime took the paused track meanwhile: continue it
    if (!on) paused_by_quiet = false;
    view.quiet = on;                               // only the status icon shows it (user 2026-12-02: no overlay)
    printf("[QUIET] %s\n", on ? "on" : "off");
    say_phrase(on ? "phrases/sound.silent_mode_on.wav" : "phrases/sound.silent_mode_off.wav", "quiet mode", true);
}

// ---- Voice commands by example (0.15.0, user: "включи плеер" said by the user, recognised on the clock) ----
// Hold the VOLUME knob: after 0.4 s a short beep, say the command, release. Music pauses meanwhile (the
// microphone would hear the speaker) and goes on afterwards unless the command changes it. The user
// teaches each command three times in SETTINGS → Голосовые команды; the takes are kept in Flash (one
// 4 KB sector per command, sectors -15..-8 from the end). A short knob press stays quiet mode.
#define VC_COUNT 8u
#define VC_TAKES 3u
#define VC_HOLD_MS 400u
#define VC_LIMIT_MAX 13.8f                       // the largest distance accepted (0.15.2, from the probes)
#define VC_MAGIC 0x43563247u                     // "G2VC"
#define VC_OFFSET(c) (PICO_FLASH_SIZE_BYTES - (15u - (c)) * FLASH_SECTOR_SIZE)
typedef struct {
    uint32_t magic, hash;
    uint8_t cmd, takes, pad[2];
    float intra;                                 // largest distance between the user's own takes
    kws_feat_t take[VC_TAKES];
    uint8_t fill[3840 - 16 - VC_TAKES * sizeof(kws_feat_t)];   // whole Flash pages: programmed as it is
} vc_store_t;
_Static_assert(sizeof(vc_store_t) <= FLASH_SECTOR_SIZE && sizeof(vc_store_t) % FLASH_PAGE_SIZE == 0, "whole pages of one sector");
static const ui_text_t vc_name[VC_COUNT] = {T_VC_PLAY, T_VC_STOP, T_VC_NEXT, T_VC_TIME, T_VC_DATE, T_VC_TIMER, T_VC_QUIET, T_VC_ALARM};
static const char *const vc_action[VC_COUNT] = {"music play", "music pause", "music next", "say time", "say date",
                                                "timer 1 start", "quiet toggle", "say alarm"};
static const player_note_t vc_beep_go[] = {{1800, 60}};
static const player_note_t vc_beep_ok[] = {{1400, 50}, {0, 30}, {2100, 70}};
static const player_note_t vc_beep_no[] = {{500, 110}, {0, 70}, {380, 160}};

static struct {
    enum { VC_IDLE, VC_WAIT, VC_BEEP, VC_LISTEN } st;
    bool down;                                   // the knob is held
    uint64_t press_ms, beep_ms, listen_ms;
    bool in_screen;                              // started from SETTINGS → Голосовые команды
    bool probe;                                  // there: recognise without acting
    unsigned sel, take;                          // there: the command taught, the next take
    char result[48], detail[48];
    bool timed;                                  // started from the page: listens 2.5 s, no knob (0.15.4)
} vc;
// The last outcome for the page (0.15.4), as numbers: the page words it in its own language.
typedef enum { VCR_NONE, VCR_NOTHING, VCR_TAKE, VCR_SAVED, VCR_SAVE_FAILED, VCR_PROBE, VCR_ALREADY, VCR_FORGOT, VCR_USED } vc_res_t;
static struct { uint32_t seq; uint8_t kind, take; int8_t cmd; bool ok; float d, lim, next, spread; } vc_last;
static void vc_note(vc_res_t kind) { vc_last.kind = (uint8_t)kind; ++vc_last.seq; }
static kws_t vc_k;
static kws_feat_t vc_f;
static vc_store_t vc_pending;
static uint32_t vc_hash(const vc_store_t *s) {
    const uint8_t *p = (const uint8_t *)&s->cmd;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof *s - offsetof(vc_store_t, cmd); ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static const vc_store_t *vc_stored(unsigned c) {
    const vc_store_t *s = (const vc_store_t *)(XIP_BASE + VC_OFFSET(c));
    return s->magic == VC_MAGIC && s->cmd == c && s->takes >= 1 && s->takes <= VC_TAKES && s->hash == vc_hash(s) ? s : NULL;
}
static bool vc_any(void) { for (unsigned c = 0; c < VC_COUNT; ++c) if (vc_stored(c)) return true; return false; }
static bool vc_busy(void) { return vc.st != VC_IDLE; }

static uint32_t vc_target;
static const void *vc_src;
static void vc_write(void *arg) {
    (void)arg;
    flash_range_erase(vc_target, FLASH_SECTOR_SIZE);
    if (vc_src) flash_range_program(vc_target, (const uint8_t *)vc_src, sizeof(vc_store_t));
}
static bool vc_save(unsigned c, const vc_store_t *s) {      // NULL: forget the command
    vc_target = VC_OFFSET(c); vc_src = s;
    int rc = flash_safe_execute(vc_write, NULL, 500);
    bool ok = rc == PICO_OK && (!s || vc_stored(c));
    printf("[VOICE-CMD] %s %u (%s): %s\n", s ? "saved" : "forgot", c + 1u, T(vc_name[c]), ok ? "ok" : "FAILED");
    return ok;
}

// Listening: the microphone at 44.1 kHz, the music paused (it goes on by itself after vc_busy()).
static void vc_begin(uint64_t now) {
    music_interrupt("voice command");
    if (chime.on) chime_stop();
    player_stop();
    mic_start();
    player_pattern(vc_beep_go, COUNT_OF(vc_beep_go), false, "voice beep");
    vc.st = VC_BEEP; vc.beep_ms = now;
    printf("[VOICE-CMD] listening%s\n", vc.in_screen ? (vc.probe ? " (probe)" : " (teaching)") : "");
}

static void vc_end_listen(void) {
    mic_capture(false);
    mic_stop();
    if (!player_active()) audio_out_stop();      // the silent clock of the microphone
}

static void vc_recognise(char *result, size_t rsize, char *detail, size_t dsize, int *cmd_out) {
    float best = 1e9f, second = 1e9f; int bc = -1;
    for (unsigned c = 0; c < VC_COUNT; ++c) {
        const vc_store_t *s = vc_stored(c);
        if (!s) continue;
        float d = 1e9f;
        for (unsigned t = 0; t < s->takes; ++t) { float x = kws_distance(&vc_f, &s->take[t]); if (x < d) d = x; }
        if (d < best) { second = best; best = d; bc = (int)c; } else if (d < second) second = d;
    }
    float intra = bc >= 0 ? vc_stored((unsigned)bc)->intra : 0;
    // 0.15.2: twice the spread (20-30 in the tests) let "стой" through as "Стоп" at 20.0, with no other
    // command near enough in length to compare. Measured with the user's voice: right matches 10.6-13.2,
    // foreign phrases 14.0-20.0, so at most 13.8.
    float limit = 2.0f * (intra > 6.0f ? intra : 6.0f);
    if (limit > VC_LIMIT_MAX) limit = VC_LIMIT_MAX;
    bool ok = bc >= 0 && best <= limit && (second > 1e8f || best <= 0.88f * second);
    *cmd_out = ok ? bc : -1;
    vc_last.cmd = (int8_t)bc; vc_last.ok = ok; vc_last.d = bc >= 0 ? best : 0; vc_last.lim = limit; vc_last.next = second < 1e8f ? second : 0;
    snprintf(result, rsize, "%s", ok ? T(vc_name[bc]) : T(T_VC_UNKNOWN));
    if (bc >= 0) snprintf(detail, dsize, T(T_VC_DETAIL_FMT), (double)best, (double)limit, second < 1e8f ? (double)second : 0.0);
    else snprintf(detail, dsize, "-");
    printf("[VOICE-CMD] %u frames: nearest %d %s at %.2f (limit %.2f), next %.2f -> %s\n", vc_f.n, bc + 1,
           bc >= 0 ? T(vc_name[bc]) : "-", (double)best, (double)limit, (double)second, ok ? "accepted" : "not understood");
}

static void web_command_run_inner(char *c, uint32_t id);
static void vc_finish(void) {
    bool got = kws_end(&vc_k, &vc_f);
    vc_end_listen();
    printf("[VOICE-CMD] heard %u frames, kept %d..%d, level %.0f..%.0f dB, lost %lu\n", vc_k.n, vc_k.kept_from, vc_k.kept_to,
           (double)vc_k.lo_db, (double)vc_k.hi_db, (unsigned long)mic_capture_lost());
    vc.st = VC_IDLE;
    if (!got) {
        printf("[VOICE-CMD] no word heard (%u frames, lost %lu)\n", vc_k.n, (unsigned long)mic_capture_lost());
        snprintf(vc.result, sizeof vc.result, "%s", T(T_VC_NOTHING)); vc.detail[0] = 0;
        vc_note(VCR_NOTHING);
        player_pattern(vc_beep_no, COUNT_OF(vc_beep_no), false, "voice beep");
        return;
    }
    if (vc.in_screen && !vc.probe) {                         // teaching: one more take
        unsigned c = vc.sel;
        if (vc.take == 0) { memset(&vc_pending, 0, sizeof vc_pending); vc_pending.magic = VC_MAGIC; vc_pending.cmd = (uint8_t)c; }
        vc_pending.take[vc.take] = vc_f;
        printf("[VOICE-CMD] %u (%s): take %u, %u frames\n", c + 1u, T(vc_name[c]), vc.take + 1u, vc_f.n);
        if (++vc.take < VC_TAKES) {
            vc_last.cmd = (int8_t)c; vc_last.take = (uint8_t)vc.take; vc_note(VCR_TAKE);
            snprintf(vc.result, sizeof vc.result, T(T_VC_TAKE_FMT), vc.take, VC_TAKES);
            vc.detail[0] = 0;
            player_pattern(vc_beep_ok, COUNT_OF(vc_beep_ok), false, "voice beep");
            return;
        }
        float intra = 0;
        for (unsigned a = 0; a < VC_TAKES; ++a)
            for (unsigned b = a + 1; b < VC_TAKES; ++b) { float d = kws_distance(&vc_pending.take[a], &vc_pending.take[b]); if (d > intra) intra = d; }
        vc_pending.takes = VC_TAKES; vc_pending.intra = intra; vc_pending.hash = vc_hash(&vc_pending);
        vc.take = 0;
        bool ok = vc_save(c, &vc_pending);
        snprintf(vc.result, sizeof vc.result, "%s", T(ok ? T_VC_SAVED : T_VC_SAVE_FAILED));
        snprintf(vc.detail, sizeof vc.detail, T(T_VC_INTRA_FMT), (double)intra);
        vc_last.cmd = (int8_t)c; vc_last.spread = intra; vc_note(ok ? VCR_SAVED : VCR_SAVE_FAILED);
        player_pattern(ok ? vc_beep_ok : vc_beep_no, ok ? COUNT_OF(vc_beep_ok) : COUNT_OF(vc_beep_no), false, "voice beep");
        return;
    }
    int cmd;
    vc_recognise(vc.result, sizeof vc.result, vc.detail, sizeof vc.detail, &cmd);
    vc_note(vc.in_screen ? VCR_PROBE : VCR_USED);
    if (cmd < 0) { player_pattern(vc_beep_no, COUNT_OF(vc_beep_no), false, "voice beep"); return; }
    if (vc.in_screen) { player_pattern(vc_beep_ok, COUNT_OF(vc_beep_ok), false, "voice beep"); return; }   // probe: nothing done
    // act: the music stays as the command wants it
    if (cmd == 1) mr.play = false;                             // stop: it does not come back
    if (cmd == 0 && mr.pending && mr.play) return;              // play: it comes back by itself
    if (cmd == 2) mr.pending = mr.play = false;
    char c[24];
    snprintf(c, sizeof c, "%s", vc_action[cmd]);
    if (cmd == 1 || cmd == 2 || cmd == 5 || cmd == 6) player_pattern(vc_beep_ok, COUNT_OF(vc_beep_ok), false, "voice beep");
    web_command_run_inner(c, 0);
}

static void vc_service(uint64_t now) {
    if (vc.st == VC_IDLE) {
        if (!vc.down || now - vc.press_ms < VC_HOLD_MS || !(vc.in_screen || vc_any())) return;
        // 0.15.1 (test of 0.15.0: commands were taught again by accident while browsing the list): a taught
        // command is taught again only after 2 has forgotten it.
        if (vc.in_screen && !vc.probe && vc.take == 0 && vc_stored(vc.sel)) {
            vc.down = false;
            snprintf(vc.result, sizeof vc.result, "%s", T(T_VC_ALREADY)); vc.detail[0] = 0;
            vc_last.cmd = (int8_t)vc.sel; vc_note(VCR_ALREADY);
            player_pattern(vc_beep_no, COUNT_OF(vc_beep_no), false, "voice beep");
            return;
        }
        vc.st = VC_WAIT; vc_begin(now);
        return;
    }
    mic_service();
    if (vc.st == VC_BEEP) {                                     // the beep must not be in the recording
        if (player_active() && now - vc.beep_ms < 400u) return;
        player_stop();
        mic_service();
        kws_begin(&vc_k);
        mic_capture(true);
        vc.st = VC_LISTEN; vc.listen_ms = now;
        return;
    }
    static int16_t chunk[512];
    unsigned n;
    while ((n = mic_read(chunk, COUNT_OF(chunk))) > 0) kws_push(&vc_k, chunk, n);
    bool released = vc.timed ? now - vc.listen_ms >= 2500u : !vc.down;
    if (released || vc_k.n >= KWS_MAX_IN || now - vc.listen_ms > 4000u) { vc_finish(); vc.timed = false; }
}

// The VOLUME knob: true when the event belongs to a voice command (the release after listening).
static bool vc_key(const input_event_t *e, bool in_screen) {
    if (e->key != KEY_VOLUME_ENC || e->type == INPUT_TURN) return false;
    uint64_t now = to_ms_since_boot(get_absolute_time());
    if (e->type == INPUT_PRESS) {
        bool allowed = in_screen || screen == SCREEN_HOME || screen == SCREEN_TIMERS || screen == SCREEN_PLAYER || screen == SCREEN_COLLECTIONS;
        vc.down = allowed; vc.press_ms = now; vc.in_screen = in_screen;
        return false;
    }
    vc.down = false;                                            // release
    if (vc.st == VC_IDLE) return false;                         // a short press: as before (quiet mode)
    if (vc.st == VC_BEEP) { vc_end_listen(); player_stop(); vc.st = VC_IDLE; }   // released during the beep
    return true;                                                // vc_service finishes the listening
}

// SETTINGS → Голосовые команды: the TIMER encoder chooses a command, holding the VOLUME knob teaches it
// (three takes) or, in the probe, shows what was understood; 5 switches teaching/probe; 2 forgets the
// chosen command; 4 long leaves.
static void vcmd_screen_start(void) {
    memset(vc.result, 0, sizeof vc.result); vc.detail[0] = 0;
    vc.sel = 0; vc.take = 0; vc.probe = false;
    kws_init();
}
static void vcmd_screen_input(const input_event_t *e) {
    if (vc_key(e, true)) return;
    if (vc.st != VC_IDLE) return;
    if (e->type == INPUT_TURN && e->key == KEY_TIMER_ENC) {
        vc.sel = (vc.sel + VC_COUNT + (e->steps < 0 ? VC_COUNT - 1u : 1u)) % VC_COUNT;
        vc.take = 0; vc.result[0] = 0; vc.detail[0] = 0;
    } else if (e->type == INPUT_RELEASE && e->key == KEY_SETTINGS) {
        vc.probe = !vc.probe; vc.take = 0; vc.result[0] = 0; vc.detail[0] = 0;
    } else if (e->type == INPUT_RELEASE && e->key == KEY_ALARM && !vc.probe) {
        if (vc_stored(vc.sel)) vc_save(vc.sel, NULL);
        vc.take = 0; snprintf(vc.result, sizeof vc.result, "%s", T(T_VC_FORGOTTEN)); vc.detail[0] = 0;
        vc_last.cmd = (int8_t)vc.sel; vc_note(VCR_FORGOT);
    }
}
static void vcmd_screen_stop(void) {
    if (vc.st != VC_IDLE) { vc_end_listen(); vc.st = VC_IDLE; }
    vc.down = false; vc.in_screen = false; vc.timed = false;
}

// For /api/clock (0.15.4): what is taught (spread x10, -1 not taught), whether it listens, the last outcome.
const char *vc_json(void) {
    static char j[360];
    int n = snprintf(j, sizeof j, "\"vc\":{\"busy\":%s,\"sel\":%u,\"take\":%u,\"probe\":%s,\"list\":[",
                     vc.st != VC_IDLE ? "true" : "false", vc.sel + 1u, vc.take, vc.probe ? "true" : "false");
    for (unsigned c = 0; c < VC_COUNT; ++c) {
        const vc_store_t *s = vc_stored(c);
        n += snprintf(j + n, sizeof j - (size_t)n, "%s%d", c ? "," : "", s ? (int)(s->intra * 10.0f + 0.5f) : -1);
    }
    snprintf(j + n, sizeof j - (size_t)n,
             "],\"last\":{\"seq\":%lu,\"kind\":%u,\"cmd\":%d,\"ok\":%s,\"take\":%u,\"d\":%.2f,\"lim\":%.2f,\"next\":%.2f,\"spread\":%.1f}},",
             (unsigned long)vc_last.seq, vc_last.kind, vc_last.cmd + 1, vc_last.ok ? "true" : "false", vc_last.take,
             (double)vc_last.d, (double)vc_last.lim, (double)vc_last.next, (double)vc_last.spread);
    return j;
}

// From the page (0.15.4): "vc teach N", "vc probe", "vc forget N". The clock opens its voice-command
// screen, so the listening shows there ("Говорите..."); it listens 2.5 s after the beep, no knob.
static bool vc_page(const char *c) {
    unsigned n = 0;
    bool teach = sscanf(c, "vc teach %u", &n) == 1, forget = sscanf(c, "vc forget %u", &n) == 1, probe = !strcmp(c, "vc probe");
    if (!teach && !forget && !probe) return false;
    if ((teach || forget) && (n < 1 || n > VC_COUNT)) return false;
    if (vc.st != VC_IDLE) return false;                       // already listening
    if (screen != SCREEN_TEST || test.kind != TEST_VCMD) test_start(TEST_VCMD);
    vc.in_screen = true;
    if (forget) {
        vc.sel = n - 1u; vc.probe = false;
        if (vc_stored(vc.sel)) vc_save(vc.sel, NULL);
        vc.take = 0; snprintf(vc.result, sizeof vc.result, "%s", T(T_VC_FORGOTTEN)); vc.detail[0] = 0;
        vc_last.cmd = (int8_t)vc.sel; vc_note(VCR_FORGOT);
        return true;
    }
    if (teach) {
        if (vc.sel != n - 1u || vc.probe) vc.take = 0;        // another command: its takes start again
        vc.sel = n - 1u; vc.probe = false;
        if (vc.take == 0 && vc_stored(vc.sel)) { vc_last.cmd = (int8_t)vc.sel; vc_note(VCR_ALREADY); return true; }
    } else {
        if (!vc_any()) return false;
        vc.probe = true;
    }
    vc.timed = true;
    vc.st = VC_WAIT; vc_begin(to_ms_since_boot(get_absolute_time()));
    return true;
}
static void vcmd_screen_draw(void) {
    char n[24], hint[112];
    const vc_store_t *s = vc_stored(vc.sel);
    snprintf(n, sizeof n, "%u/%u%s", vc.sel + 1u, VC_COUNT, s ? " OK" : "");
    if (vc.st != VC_IDLE) snprintf(hint, sizeof hint, "%s", T(T_VC_SPEAK));
    else if (vc.result[0]) snprintf(hint, sizeof hint, "%s%s%s", vc.result, vc.detail[0] ? " · " : "", vc.detail);
    else snprintf(hint, sizeof hint, "%s", T(vc.probe ? T_VC_HINT_PROBE : T_VC_HINT_TEACH));
    ui_demo(T(vc.probe ? T_VC_PROBE : T_VC_TEACH), n, vc.probe && vc.result[0] && vc.st == VC_IDLE ? vc.result : T(vc_name[vc.sel]),
            hint, vc.st != VC_IDLE);
}

static void handle_input(const input_event_t *e) {
    last_input_ms = to_ms_since_boot(get_absolute_time());
    if (e->type == INPUT_TURN) printf("[INPUT] %s %+d\n", inputs_key_name(e->key), e->steps);
    else if (e->type == INPUT_PRESS) printf("[INPUT] %s pressed\n", inputs_key_name(e->key));
    else printf("[INPUT] %s released after %lu ms%s\n", inputs_key_name(e->key), (unsigned long)e->held_ms,
                e->held_ms >= INPUT_LONG_PRESS_MS ? " (long)" : "");
    // A ringing alarm takes every key: ALARM stops, TIMER_MODE snoozes, the volume encoder works.
    if (alarms.ringing >= 0) { ringing_input(e); return; }
    // A finished timer: the first key press acknowledges it and does nothing else.
    int f = finished_index();
    if (e->type == INPUT_PRESS && f >= 0) {
        g2_timer_acknowledge(&timers[f]);
        swallow_release = e->key;
        printf("[TIMER] T%d acknowledged\n", f + 1);
        if (finished_index() < 0 && alert_owner) { player_stop(); alert_owner = false; }
        return;
    }
    // A birthday notice, then a missed alarm: the same, one press per notice.
    if (e->type == INPUT_PRESS && birthday_mask) {
        unsigned i = 0;
        while (!(birthday_mask & (1u << i))) ++i;
        birthday_mask &= (uint16_t)~(1u << i);
        swallow_release = e->key;
        printf("[BIRTHDAY] %u acknowledged\n", i + 1);
        if (!birthday_mask) {
            birthday_melody_pending = false;
            if (birthday_melody_playing) { player_stop(); birthday_melody_playing = false; }
        }
        return;
    }
    if (e->type == INPUT_PRESS && alarms.missed_mask) {
        g2_alarms_acknowledge_missed(&alarms);
        swallow_release = e->key;
        puts("[ALARM] missed alarm acknowledged");
        return;
    }
    if (screen == SCREEN_TEST) {                  // the check gets every key and both encoders (0.8.4)
        if (e->type == INPUT_RELEASE && swallow_release == (int)e->key) { swallow_release = -1; return; }
        test_input(e);
        return;
    }
    if (e->type == INPUT_RELEASE && swallow_release == (int)e->key) { swallow_release = -1; return; }
    if (vc_key(e, false)) return;                 // VOLUME knob held: a voice command (0.15.0)
    if (e->type == INPUT_PRESS) return;           // actions happen on release (short/long known)
    bool hold = e->type == INPUT_RELEASE && e->held_ms >= INPUT_LONG_PRESS_MS;

    if (e->type == INPUT_TURN && e->key == KEY_VOLUME_ENC && bt_volume_turn(e->steps)) return;   // as in G1 (0.9.3)
    if (e->type == INPUT_TURN && e->key == KEY_VOLUME_ENC) {
        int v = (int)settings.volume + e->steps * 2;
        settings.volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        show_volume();
        volume_led_until_ms = to_ms_since_boot(get_absolute_time()) + 2000u;
        return;
    }
    if (screen == SCREEN_MENU && e->key != KEY_VOLUME_ENC) { menu_input(e); return; }
    if (screen == SCREEN_COLLECTIONS && e->key != KEY_VOLUME_ENC) { collections_input(e); return; }
    if (screen == SCREEN_BT_LIST && e->key != KEY_VOLUME_ENC) { bt_list_input(e); return; }
    if (screen == SCREEN_NET_LIST && e->key != KEY_VOLUME_ENC) { net_list_input(e); return; }
    if (screen == SCREEN_PLAYER && e->key != KEY_VOLUME_ENC) { player_input(e, hold); return; }
    if (screen >= SCREEN_ALARMS && screen != SCREEN_PLAYER && e->key != KEY_VOLUME_ENC && alarm_screen_input(e)) return;
    if (e->key == KEY_TIMER_ENC || e->key == KEY_TIMER_MODE || screen == SCREEN_EDIT) { handle_timer_input(e, hold); return; }
    if (e->key == KEY_VOLUME_ENC && !hold) { quiet_press(); return; }   // quiet mode on/off (0.8.0; was "mute")
    if (e->key == KEY_MINUS && screen == SCREEN_TIMERS) { screen = SCREEN_HOME; return; }   // back to the clock
    // Spoken information as in G1 (0.13.0): MINUS short = date (a timer runs: its time left),
    // MINUS hold = next alarm, MODE hold = time.
    if (e->key == KEY_MINUS && hold) { say_next_alarm(); return; }
    if (e->key == KEY_MINUS) { if (any_timer_active()) say_timers(); else say_date(); return; }
    if (e->key == KEY_MODE && hold) { say_time(); return; }
    if (e->key == KEY_ALARM && !hold) {            // alarm list; with snoozes pending: cancel them (as G1)
        unsigned n = g2_alarms_cancel_snoozes(&alarms);
        if (n) { ui_overlay(T(T_SNOOZE_CANCELLED), n > 1 ? T(T_ALL_ALARMS) : "", 1500); printf("[ALARM] %u snooze(s) cancelled\n", n); }
        else open_alarms(NULL);
        return;
    }
    if (e->key == KEY_ALARM && hold) { music_open(); return; }   // the music player
    if (e->key == KEY_SETTINGS && hold) { menu_start(); return; }   // SETTINGS menu (0.5.0)
    if (e->key == KEY_SETTINGS) { ui_overlay(T(T_HINT_MENU_HOLD), "", 1500); return; }
    ui_overlay(inputs_key_name(e->key), T(hold ? T_LONG_PRESS : T_SHORT_PRESS), 800);
}

static void draw(uint64_t now) {
    fb_time_forget();               // only ui_clock() leaves a colon for ui_clock_colon_tick()
    led_preview = screen == SCREEN_MENU && menu.mode == MENU_VALUE && (menu.open == MI_LED_BRIGHTNESS || menu.open == MI_LED_NIGHT);
    brightness_service();
    // Burn-in protection (0.8.4): the picture moves to the next of nine positions every three minutes.
    static const int8_t shift_xy[9][2] = {{0, 0}, {2, 0}, {2, 1}, {0, 1}, {-2, 1}, {-2, 0}, {-2, -1}, {0, -1}, {2, -1}};
    unsigned sp = settings.oled_shift && screen != SCREEN_TEST ? (unsigned)(now / 180000u) % 9u : 0u;
    ssd1322_shift(shift_xy[sp][0], shift_xy[sp][1]);
    if (alarms.ringing >= 0) {
        ui_alarm_ringing((unsigned)alarms.ringing, settings.alarm_name[alarms.ringing], alarms.ring_hour, alarms.ring_minute, audio_out_get_volume(),
                         (now - alarms.ring_started_ms) % 1000u < 300u);
        return;
    }
    int f = finished_index();
    if (f >= 0) {
        unsigned more = 0;
        for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) if ((int)i != f && timers[i].state == G2_TIMER_FINISHED) ++more;
        ui_timer_finished((unsigned)f, timers[f].started_s, more, (now / 500u) % 2u == 0);
        return;
    }
    if (birthday_mask) {
        unsigned i = 0, more = 0;
        while (!(birthday_mask & (1u << i))) ++i;
        for (unsigned k = i + 1; k < CLOCK_BIRTHDAY_COUNT; ++k) if (birthday_mask & (1u << k)) ++more;
        const birthday_t *b = &settings.birthdays[i];
        unsigned age = b->birth_year && view.local.year > b->birth_year ? view.local.year - b->birth_year : 0;
        ui_birthday(i, settings.birthday_name[i], b, age, more);
        return;
    }
    if ((screen == SCREEN_EDIT || screen == SCREEN_ALARM_EDIT || screen == SCREEN_ALARM_VOLUME) &&
        now > last_input_ms && now - last_input_ms >= EDITOR_IDLE_MS) {
        preview_stop();
        puts("[UI] editor idle for 60 s: cancelled, nothing saved");
        screen = SCREEN_HOME;
    }
    if (screen == SCREEN_MENU && now > last_input_ms && now - last_input_ms >= EDITOR_IDLE_MS) {
        menu_result_t r = menu_leave(&menu);           // a value being changed goes back to the saved one
        if (r.kind == MENU_R_REVERT) menu_handle(r);
        puts("[MENU] idle for 60 s: closed");
        menu_exit();
    }
    if (ui_overlay_active(now) || screen == SCREEN_HOME) { ui_clock(&view); return; }
    if (screen == SCREEN_MENU) { menu_draw(now); return; }
    if (screen == SCREEN_TEST) { test_draw(now); return; }
    if (screen == SCREEN_EDIT) { ui_timer_editor(selected, &editor); return; }
    if (screen == SCREEN_ALARM_EDIT) {
        static char label[128];
        label[0] = 0;
        if (alarm_editor.track_index < lib.ntrack) lib_track_title(&lib, alarm_editor.track_index, label, sizeof label);
        ui_alarm_editor(&alarm_editor, alarm_preview, alarm_hint, label[0] ? label : T(T_NO_MUSIC));
        return;
    }
    if (screen == SCREEN_COLLECTIONS) { collections_draw(); return; }
    if (screen == SCREEN_BT_LIST) { bt_list_draw(); return; }
    if (screen == SCREEN_NET_LIST) { net_list_draw(); return; }
    if (screen == SCREEN_ALARM_VOLUME) { ui_alarm_volume(volume_draft, ramp_draft); return; }
    if (screen == SCREEN_PLAYER) {
        const char *coll = mp.coll >= 0 ? lib_coll_name(&lib, (unsigned)mp.coll) : T(T_ALL_MUSIC);
        ui_player_t pv = {mp.title, coll, mp.play.pos + 1u, mp.play.count, (unsigned)mp.play.mode, mp.paused || player_paused(),
                          !sd_ok, music_playing_now() ? player_position_s() : 0, music_sleep_minutes(&mp.sleep, now), view.timers};
        ui_player(&pv);
        return;
    }
    if (now >= screen_until_ms) { screen = SCREEN_HOME; ui_clock(&view); return; }
    if (screen == SCREEN_ALARMS) {
        static char names[CLOCK_ALARM_COUNT][48];
        const char *labels[CLOCK_ALARM_COUNT];
        for (unsigned i = 0; i < CLOCK_ALARM_COUNT; ++i) {
            int t = track_of_id(settings.alarm_track_id[i]);
            if (t >= 0) lib_track_title(&lib, (unsigned)t, names[i], sizeof names[i]);
            else snprintf(names[i], sizeof names[i], "%s", T(T_SIGNAL));   // file missing: the signal rings
            labels[i] = names[i];
        }
        ui_alarm_list(settings.alarms, alarm_selected, settings.alarm_volume, settings.alarm_ramp, alarm_hint, labels);
        return;
    }
    ui_timers(view.timers, selected, timer_hint);
}

static bool settings_loaded;
#ifdef G2_ENABLE_BT
static int bt_main_result = -1;                 // repeated in the start-up text (0.9.2: the first print comes too early)
#endif
// The start-up text is printed whenever a terminal opens the USB port, so it is never missed
// (0.1.0 printed it once, 1.5 s after reset, before the terminal had reconnected).
static void banner(void) {
    printf("\n=== %s %s (%s %s) ===\n", CLOCK_DEVICE_MODEL, G2_FIRMWARE_VERSION, __DATE__, __TIME__);
    printf("[SETTINGS] %s\n", settings_loaded ? "loaded from Flash" : "defaults (nothing saved yet)");
    printf("[RADIO] %s\n", radio_ok ? "ready" : "unavailable; clock continues offline");
#ifdef G2_ENABLE_BT
    if (radio_ok) printf("[BT] stack started (btstack_main=%d), saved speaker %s, connect at start %s\n", bt_main_result,
                         settings.bt_addr[0] ? settings.bt_addr : "-", settings.bt_auto ? "on" : "off");
#endif
    printf("[INPUT] touch keys %s, polarity %s\n", inputs_mcp_present() ? "on MCP23017" : "on GPIO",
           inputs_touch_inverted() ? "inverted" : "normal");
    printf("[SD] %s\n", sd_ok ? "FAT32 ready (2 MHz)" : "not ready");
}

static void help(void) {
    puts("Commands: help | status | time | rtc-set YYYY MM DD HH MM SS | ntp");
    puts("          wifi SSID PASSWORD | wifi-forget | save");
    puts("          play N|path | stop | vol 0-100 | sd | timer 1|2 start|pause|reset|set SECONDS");
    puts("          (timer set works on a stopped timer; reset a paused one first)");
    puts("          alarm | alarm N on|off | alarm N HH:MM [daily|weekdays|weekends|1..7] [signal|music T|random]");
    puts("          alarm-test N | alarm-vol 0-100 | alarm-ramp on|off | tracks | next-alarm\n"
         "          say [HH MM] | say-date | say-alarm | say-timer   (speech, 0.13.0) | perf   (measurements, 0.13.4)");
    puts("          lang ru|de|en (OLED language) | font pixel|smooth | clockface classic|seg|pixel|smooth | menu");
    puts("          chime (settings) | chime-mode off|strikes|beep|voice | exact on|off | demo [N] | mic [check|off] | chime-test [0-23|half] | led-bright 0-20 |");
    puts("          wav PATH (play a WAV from the card) | quiet [on|off]");
    puts("          wav-check PATH (read test) | bell [N] (built-in bell) | tone [Hz [rate]] | iso display|leds|wifi on|off");
    puts("          sd-load on|off (card traffic during a tone) | pad-drive spi|i2s 2|4|8|12 [fast]");
    puts("          bday | bday N on|off | bday N DD.MM HH:MM [YYYY] | bday-test N");
    puts("          flip on|off | contrast 0-255 | touch auto|normal|inverted | led R G B (held) | led-off");
}

static void status(void) {
    printf("[STATUS] %s %s (%s %s), radio %s, SD %s, MCP23017 %s, BME280 %s, touch %s\n",
           CLOCK_DEVICE_MODEL, G2_FIRMWARE_VERSION, __DATE__, __TIME__, radio_ok ? "on" : "off", sd_ok ? "FAT32" : "not ready",
           inputs_mcp_present() ? "yes" : "no", bme280_present() ? "yes" : "no", inputs_touch_inverted() ? "inverted" : "normal");
    printf("[STATUS] alarm volume %u %%, fade-in %s, ringing %d, missed mask 0x%02x\n", settings.alarm_volume,
           settings.alarm_ramp ? "on" : "off", alarms.ringing + 1, alarms.missed_mask);
    // the network name is never printed (0.9.0: this line printed it before)
    printf("[STATUS] volume %u %%%s, OLED %s, Wi-Fi %s (%s)\n", settings.volume, quiet_active(&quiet) ? " (quiet mode)" : "", settings.oled_flip ? "flipped" : "normal",
           settings.wifi_ssid[0] ? "***" : "not set", network_text);
    {
        uint32_t sent, skipped;
        ssd1322_stats(&sent, &skipped);
        printf("[STATUS] OLED whole frames sent %lu, skipped as unchanged %lu (0.13.2)\n", (unsigned long)sent, (unsigned long)skipped);
    }
    {                                                   // memory (0.9.0: Bluetooth added about 90 KB)
        extern char __bss_end__, __StackLimit;
        struct mallinfo mi = mallinfo();
        // 0.12.1: the heap area (arena) only grows to its high-water mark; what is free inside it is reused.
        // A leak shows as "in use" growing, not as "never used" shrinking.
        printf("[STATUS] RAM: static end %p, heap in use %lu bytes, free inside the heap %lu, never used %lu bytes\n",
               (void *)&__bss_end__, (unsigned long)mi.uordblks, (unsigned long)mi.fordblks,
               (unsigned long)((uintptr_t)&__StackLimit - (uintptr_t)&__bss_end__ - (uintptr_t)mi.arena));
    }
    network_time_status();
}

static void sd_start(void) {
    gpio_put(G2_PIN_SD_CS, 1);
    sd_spi_set_data_hz(G2_SPI_HZ);        // also after a re-initialisation (0.6.4: it fell back to 4 MHz)
    sd_ok = card_mount();                 // FatFs (0.7.0): long names, FAT32 and exFAT
    spi_set_baudrate(spi1, G2_SPI_HZ);
    printf("[SD] %s\n", sd_ok ? "card ready (2 MHz)" : "not ready");
    scan_music();
}

static void list_alarms(void) {
    char days[8];
    for (unsigned i = 0; i < CLOCK_ALARM_COUNT; ++i) {
        const alarm_entry_t *a = &settings.alarms[i];
        printf("[ALARM] %u %-3s %02u:%02u %-7s %s", i + 1, a->enabled ? "ON" : "off", a->hour, a->minute,
               g2_alarm_days_text(a->weekdays, days), alarm_sound_name(a->sound));
        if (a->sound == ALARM_SOUND_MUSIC) {
            int t = track_of_id(settings.alarm_track_id[i]);
            if (t >= 0) printf(" %d: %s/%s", t + 1, lib_coll_name(&lib, lib_track_coll(&lib, (unsigned)t)), lib_track_file(&lib, (unsigned)t));
            else printf(" (file missing: signal)");
        }
        if (alarms.snooze[i].pending) printf(", snoozed until %02u:%02u", alarms.snooze[i].hour, alarms.snooze[i].minute);
        puts("");
    }
    printf("[ALARM] volume %u %%, fade-in %s, %u tracks in the library\n", settings.alarm_volume, settings.alarm_ramp ? "on" : "off",
           lib.ntrack);
}

// alarm N on|off  |  alarm N HH:MM [days] [signal|music T|random]
static void alarm_command(char *arg) {
    unsigned n = (unsigned)atoi(arg), h, m;
    char *rest = strchr(arg, ' ');
    if (n < 1 || n > CLOCK_ALARM_COUNT || !rest) { puts("[ALARM] usage: alarm 1 07:30 weekdays music 3 | alarm 1 on|off"); return; }
    ++rest;
    alarm_entry_t a = settings.alarms[n - 1];
    if (!strcmp(rest, "on") || !strcmp(rest, "off")) a.enabled = !strcmp(rest, "on");
    else {
        if (sscanf(rest, "%u:%u", &h, &m) != 2 || h > 23 || m > 59) { puts("[ALARM] time HH:MM"); return; }
        a.hour = (uint8_t)h; a.minute = (uint8_t)m; a.enabled = true;
        char *tok = strtok(strchr(rest, ' '), " ");
        while (tok) {
            uint8_t mask;
            if (!strcmp(tok, "signal")) a.sound = ALARM_SOUND_SIGNAL;
            else if (!strcmp(tok, "random")) a.sound = ALARM_SOUND_RANDOM;
            else if (!strcmp(tok, "music")) {
                a.sound = ALARM_SOUND_MUSIC;
                char *t = strtok(NULL, " ");
                int track = t ? atoi(t) : 0;       // position in the library (`tracks` lists it)
                if (track < 1 || track > (int)lib.ntrack) { printf("[ALARM] music 1-%u (see `tracks`)\n", lib.ntrack); return; }
                a.track = (uint8_t)((track - 1) % 255 + 1);
                settings.alarm_track_id[n - 1] = lib_track_id(&lib, (unsigned)track - 1u);
            } else if (alarm_days_parse(tok, &mask)) a.weekdays = mask;
            else { printf("[ALARM] unknown: %s\n", tok); return; }
            tok = strtok(NULL, " ");
        }
    }
    save_alarm(n - 1, &a);
}

static void list_birthdays(void) {
    for (unsigned i = 0; i < CLOCK_BIRTHDAY_COUNT; ++i) {
        const birthday_t *b = &settings.birthdays[i];
        if (!b->enabled && b->month == 1 && b->day == 1 && b->hour == 9 && !b->minute && !b->birth_year) continue;
        printf("[BIRTHDAY] %u %-3s %02u.%02u. %02u:%02u", i + 1, b->enabled ? "ON" : "off", b->day, b->month, b->hour, b->minute);
        if (b->birth_year) printf(" born %u", b->birth_year);
        if (b->last_year) printf(", last %u", b->last_year);
        puts("");
    }
    puts("[BIRTHDAY] (unset dates hidden)");
}

// bday N on|off  |  bday N DD.MM HH:MM [YYYY]
static void bday_command(char *arg) {
    unsigned n = (unsigned)atoi(arg), d, mo, h, mi, y = 0;
    char *rest = strchr(arg, ' ');
    if (n < 1 || n > CLOCK_BIRTHDAY_COUNT || !rest) { puts("[BIRTHDAY] usage: bday 3 14.05 09:00 1986 | bday 3 on|off"); return; }
    ++rest;
    birthday_t b = settings.birthdays[n - 1];
    if (!strcmp(rest, "on") || !strcmp(rest, "off")) b.enabled = !strcmp(rest, "on");
    else {
        int k = sscanf(rest, "%u.%u %u:%u %u", &d, &mo, &h, &mi, &y);
        if (k < 4 || h > 23 || mi > 59) { puts("[BIRTHDAY] usage: bday 3 14.05 09:00 1986"); return; }
        b = (birthday_t){.enabled = true, .month = (uint8_t)mo, .day = (uint8_t)d, .hour = (uint8_t)h, .minute = (uint8_t)mi,
                         .last_year = 0, .birth_year = (uint16_t)(k == 5 ? y : 0)};
        if (!birthday_valid(&b)) { puts("[BIRTHDAY] invalid date or year"); return; }
    }
    settings.birthdays[n - 1] = b;
    settings_save(&settings);
    printf("[BIRTHDAY] %u %s %02u.%02u. %02u:%02u\n", n, b.enabled ? "ON" : "off", b.day, b.month, b.hour, b.minute);
}

static void handle(char *line) {
    char *arg = strchr(line, ' ');
    if (arg) *arg++ = 0;
#ifdef G2_ENABLE_BT
    if (bt_command(line, arg)) return;                 // bt-* (0.9.0)
#endif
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
        settings.wifi_mode = 0; settings.wifi_first = 0;
        if (radio_ok) net_home(0, to_ms_since_boot(get_absolute_time()));
        wifi_watch_until_ms = to_ms_since_boot(get_absolute_time()) + 60000u;
        settings_save(&settings);
    } else if (!strcmp(line, "wifi-forget")) {               // both home networks
        memset(settings.wifi_ssid, 0, sizeof settings.wifi_ssid); memset(settings.wifi_password, 0, sizeof settings.wifi_password);
        memset(settings.wifi2_ssid, 0, sizeof settings.wifi2_ssid); memset(settings.wifi2_password, 0, sizeof settings.wifi2_password);
        settings.wifi_first = 0;
        settings_save(&settings);
        if (radio_ok) { net_profiles(0); if (!net.direct) net_direct(true, to_ms_since_boot(get_absolute_time())); }
    } else if (!strcmp(line, "wifi-direct")) {               // 0.10.0: as the menu choice
        if (radio_ok) { settings.wifi_mode = 1; settings_save(&settings); net_direct(false, to_ms_since_boot(get_absolute_time())); }
    } else if (!strcmp(line, "perf")) {                      // measurements for audit stage C (0.13.4)
        player_perf_t pp; player_perf(&pp, true);
        uint32_t sent, skipped, saves, failed, save_max;
        ssd1322_stats(&sent, &skipped);
        settings_save_stats(&saves, &failed, &save_max); settings_save_stats_reset_max();
        uint64_t now_ms = to_ms_since_boot(get_absolute_time());
        printf("[PERF] over %.1f s: main loop longest pass %.1f ms; player longest gap %.1f ms\n",
               (now_ms - perf_since_ms) / 1000.0, perf_loop_max_us / 1000.0, pp.max_gap_us / 1000.0);
        if (pp.min_queue_blocks < 99u)
            printf("[PERF] clock output: underruns %lu, lowest queue %u/%u blocks (%.0f ms of sound)\n", (unsigned long)pp.underruns,
                   pp.min_queue_blocks, AUDIO_BLOCKS, pp.min_queue_blocks * AUDIO_BLOCK_FRAMES * 1000.0 / 44100.0);
        else printf("[PERF] clock output: underruns %lu, no sound measured\n", (unsigned long)pp.underruns);
#ifdef G2_ENABLE_BT
        if (pp.min_ring_frames != UINT32_MAX)
            printf("[PERF] speaker: lowest ring %lu frames (%.0f ms), ring underruns %lu\n", (unsigned long)pp.min_ring_frames,
                   pp.min_ring_frames * 1000.0 / 44100.0, (unsigned long)clock_pcm_ring_underruns());
        else puts("[PERF] speaker: no sound measured");
#endif
        printf("[PERF] OLED whole frames sent %lu, skipped %lu; settings saves %lu (failed %lu), longest %.1f ms\n",
               (unsigned long)sent, (unsigned long)skipped, (unsigned long)saves, (unsigned long)failed, save_max / 1000.0);
        // the longest pass by parts, then the slowest single run of each part (>= 1 ms), largest first
        for (int which = 0; which < 2; ++which) {
            const uint32_t *v = which ? perf_part_max : perf_worst;
            bool used[PS_COUNT] = {false};
            printf(which ? "[PERF] slowest single run:" : "[PERF] longest pass made of:");
            for (unsigned shown = 0; shown < 6u; ++shown) {
                int best = -1;
                for (int k = 0; k < PS_COUNT; ++k) if (!used[k] && v[k] >= 1000u && (best < 0 || v[k] > v[best])) best = k;
                if (best < 0) break;
                used[best] = true;
                printf(" %s %.1f ms", perf_part_name[best], v[best] / 1000.0);
            }
            puts("");
        }
        printf("[PERF] slowest track open %.0f ms; page command %.1f ms (%s); page data: clock %.1f, settings %.1f, tracks %.1f ms; "
               "network lock wait %.1f ms\n", perf_open_max_us / 1000.0, perf_cmd_max_us / 1000.0,
               perf_cmd_slowest[0] ? perf_cmd_slowest : "-", perf_pub_max_us[0] / 1000.0, perf_pub_max_us[1] / 1000.0,
               perf_pub_max_us[2] / 1000.0, (radio_ok ? wd_lock_max_us(true) : 0u) / 1000.0);
        perf_open_max_us = perf_cmd_max_us = 0; perf_cmd_slowest[0] = 0;
        memset(perf_pub_max_us, 0, sizeof perf_pub_max_us);
        perf_loop_max_us = 0; perf_since_ms = now_ms;
        perf_pass_t0 = 0;                                      // the pass printing this report is not measured
        memset(perf_worst, 0, sizeof perf_worst); memset(perf_part_max, 0, sizeof perf_part_max);
    } else if (!strcmp(line, "wifi-off")) {                  // 0.13.1: as the menu choice
        if (radio_ok) { settings.wifi_mode = 2; settings_save(&settings); if (!net.off) net_off(); }
    } else if (!strcmp(line, "wifi-home")) {                 // wifi-home [1|2]
        unsigned first = arg && atoi(arg) == 2 && net_saved(1) ? 1u : 0u;
        if (radio_ok && net_any()) {
            settings.wifi_mode = 0; settings.wifi_first = (uint8_t)first; settings_save(&settings);
            net_home(first, to_ms_since_boot(get_absolute_time()));
        } else puts("[WIFI] no home network saved");
    } else if (!strcmp(line, "wifi-status")) {
        printf("[WIFI] mode %s%s, home networks saved %u (first %u), phones %u, page requests %lu\n",
               net.off ? "off" : net.direct ? "direct" : "home", net.direct && net.auto_direct ? " (automatic)" : "",
               (unsigned)net_saved(0) + (unsigned)net_saved(1), settings.wifi_first + 1u, wd_clients(),
               (unsigned long)wd_requests());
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
    else if (!strcmp(line, "alarm")) { if (arg) alarm_command(arg); else list_alarms(); }
    else if (!strcmp(line, "alarm-test") && arg) {
        unsigned n = (unsigned)atoi(arg);
        if (n >= 1 && n <= CLOCK_ALARM_COUNT && g2_alarms_ring_now(&alarms, n - 1, settings.alarms[n - 1].hour,
                                                                   settings.alarms[n - 1].minute, to_ms_since_boot(get_absolute_time())))
            ring_begin(to_ms_since_boot(get_absolute_time()));
        else puts("[ALARM] usage: alarm-test 1..5");
    } else if (!strcmp(line, "alarm-vol") && arg) {
        int v = atoi(arg);
        settings.alarm_volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        settings_save(&settings);
    } else if (!strcmp(line, "alarm-ramp") && arg) { settings.alarm_ramp = !strcmp(arg, "on"); settings_save(&settings); }
    else if (!strcmp(line, "next-alarm")) show_next_alarm();
    else if (!strcmp(line, "say") && arg) {          // say HH MM: any time, for listening to the voice
        unsigned h, m;                               // (the line is split at the first space; 0.13.3)
        speech_plan_t p; speech_clear(&p);
        if (sscanf(arg, "%u %u", &h, &m) == 2 && h < 24u && m < 60u) { speech_time(&p, h, m); say_play(&p, "time (test)"); }
        else puts("[SPEECH] say HH MM");
    }
    else if (!strcmp(line, "say") || !strcmp(line, "say-time")) say_time();
    else if (!strcmp(line, "say-date")) say_date();
    else if (!strcmp(line, "say-alarm")) say_next_alarm();
    else if (!strcmp(line, "say-timer")) say_timers();

    else if (!strcmp(line, "clockface") && arg) {
        static const char *const faces[] = {"classic", "seg", "pixel", "smooth"};
        int f = -1;
        for (int i = 0; i < 4; ++i) if (!strcmp(arg, faces[i])) f = i;
        if (f < 0) puts("[UI] usage: clockface classic|seg|pixel|smooth");
        else { settings.clock_face = (uint8_t)f; settings_save(&settings); printf("[UI] clock face %s\n", faces[f]); }
    }
    else if (!strcmp(line, "font") && arg) {
        if (strcmp(arg, "pixel") && strcmp(arg, "smooth")) puts("[UI] usage: font pixel|smooth");
        else {
            settings.font_smooth = !strcmp(arg, "smooth");
            fb_font_pixel(!settings.font_smooth);
            settings_save(&settings);
            printf("[UI] font %s\n", settings.font_smooth ? "smooth" : "pixel");
        }
    }
    else if (!strcmp(line, "lang") && arg) {
        ui_lang_t l = !strcmp(arg, "de") ? LANG_DE : !strcmp(arg, "en") ? LANG_EN : !strcmp(arg, "ru") ? LANG_RU : LANG_COUNT;
        if (l == LANG_COUNT) puts("[UI] usage: lang ru|de|en");
        else { settings.ui_lang = (uint8_t)l; i18n_set(l); settings_save(&settings); printf("[UI] language %s\n", i18n_code(l)); }
    }
    else if (!strcmp(line, "tracks")) {              // rescan and list the library
        music_close();                               // the play list refers to the old scan
        scan_music();
        for (unsigned c = 0; c < lib.ncoll; ++c) {
            printf("[MUSIC] %s: %u tracks\n", lib_coll_name(&lib, c), lib.coll[c].count);
            for (unsigned t = lib.coll[c].first; t < lib.coll[c].first + lib.coll[c].count; ++t) printf("  %u %s\n", t + 1u, lib_track_file(&lib, t));
        }
    }
    else if (!strcmp(line, "chime-test")) {          // chime-test [0-23|half]: play now, settings as saved
        const ds1302_datetime_t *t = trusted_local();
        bool half = arg && !strcmp(arg, "half");
        int h = arg && !half ? atoi(arg) : t ? t->hour : 12;
        if (h < 0 || h > 23) puts("[CHIME] usage: chime-test [0-23|half]");
        else if (settings.chime_mode == CHIME_OFF && !half) puts("[CHIME] hourly chime is off (SETTINGS -> Signals)");
        else {                                   // music goes on afterwards, as with a due chime (0.9.7)
            music_interrupt("chime");
            if (player_active()) player_stop();
            if (half || settings.chime_mode != CHIME_VOICE || !chime_say((uint8_t)h, true))
                chime_start(half ? CHIME_HALF : CHIME_HOUR, (uint8_t)h, true);
        }
    } else if (!strcmp(line, "exact") && arg && (!strcmp(arg, "on") || !strcmp(arg, "off"))) {   // as G1 (0.14.7)
        settings.exact_hour = !strcmp(arg, "on"); speech_set_exact(settings.exact_hour != 0); settings_save(&settings);
        printf("[SPEECH] word \"exactly\" %s\n", arg);
    } else if (!strcmp(line, "mic")) {                // mic [check|off]: Check → Микрофон (0.14.9)
        if (arg && !strcmp(arg, "off")) { if (screen == SCREEN_TEST && test.kind == TEST_MIC) { test_stop(); menu_exit(); } }
        else {
            if (screen != SCREEN_TEST || test.kind != TEST_MIC) test_start(TEST_MIC);
            if (arg && !strcmp(arg, "check")) mic_check_begin(to_ms_since_boot(get_absolute_time()));
        }
    } else if (!strcmp(line, "demo")) {               // demo [N]: Check → Голос и сигналы, scene N (0.14.8)
        if (screen != SCREEN_TEST || test.kind != TEST_VOICE) test_start(TEST_VOICE);
        if (arg) demo_play((unsigned)atoi(arg) - 1u);
        else for (unsigned i = 0; i < DS_COUNT; ++i) printf("  %2u %s\n", i + 1u, T(demo_caption[i]));
    } else if (!strcmp(line, "chime-mode") && arg) {  // chime-mode off|strikes|beep|voice (0.14.0)
        int m = !strcmp(arg, "off") ? CHIME_OFF : !strcmp(arg, "strikes") ? CHIME_STRIKES : !strcmp(arg, "beep") ? CHIME_BEEP :
                !strcmp(arg, "voice") ? CHIME_VOICE : -1;
        if (m < 0) puts("[CHIME] usage: chime-mode off|strikes|beep|voice");
        else { settings.chime_mode = (uint8_t)m; settings_save(&settings); printf("[CHIME] mode %s\n", arg); }
    } else if (!strcmp(line, "quiet")) {             // quiet [on|off]: quiet mode as the encoder press
        if (arg && (!strcmp(arg, "on") || !strcmp(arg, "off")) && quiet_active(&quiet) != !strcmp(arg, "on")) quiet_press();   // as the key (0.13.10)
        static const char *const ev[QE_COUNT] = {"alarm", "timer", "chime", "half hour", "birthday"};
        static const char *const ac[3] = {"sound and light", "light only", "nothing"};
        printf("[QUIET] %s (manual %s, quiet hours %s%s)\n", quiet_active(&quiet) ? "on" : "off", quiet.manual ? "on" : "off",
               quiet.scheduled ? "now" : "not now", quiet.lifted ? ", lifted until they end" : "");
        for (unsigned i = 0; i < QE_COUNT; ++i) printf("[QUIET]   %s: %s\n", ev[i], ac[settings.quiet_actions[i] % 3u]);
    } else if (!strcmp(line, "chime")) {
        chime_cfg_t c = chime_config();
        const ds1302_datetime_t *t = trusted_local();
        static const char *const dn[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
        char off[40] = "";
        for (unsigned d = 0; d < 7u; ++d)
            if ((c.off_days >> d) & 1u) snprintf(off + strlen(off), sizeof off - strlen(off), "%s%s", off[0] ? " " : "", dn[d]);
        // 0.15.8: both windows (the test of 0.15.7 saw only the workdays one here)
        printf("[CHIME] mode %s, melody %s, half-hour %s, volume %u %%, quiet %s: workdays %02u:%02u-%02u:%02u, days off (%s) %02u:%02u-%02u:%02u%s\n",
               c.mode == CHIME_STRIKES ? "strikes" : c.mode == CHIME_BEEP ? "double beep" : c.mode == CHIME_VOICE ? "voice" : "off", c.melody ? "on" : "off",
               c.half ? "on" : "off", settings.chime_volume, c.quiet_on ? "on" : "off", c.quiet_start / 60u, c.quiet_start % 60u,
               c.quiet_end / 60u, c.quiet_end % 60u, off[0] ? off : "none", c.off_start / 60u, c.off_start % 60u, c.off_end / 60u,
               c.off_end % 60u, t && chime_quiet(&c, t->hour * 60u + t->minute) ? " (quiet now)" : "");
    }
    else if (!strcmp(line, "menu")) { last_input_ms = to_ms_since_boot(get_absolute_time()); menu_start(); }
    else if (!strcmp(line, "bday")) { if (arg) bday_command(arg); else list_birthdays(); }
    else if (!strcmp(line, "bday-test") && arg) {
        unsigned n = (unsigned)atoi(arg);
        if (n >= 1 && n <= CLOCK_BIRTHDAY_COUNT) {
            birthday_mask |= (uint16_t)(1u << (n - 1)); birthday_since_ms = to_ms_since_boot(get_absolute_time());
            birthday_melody_pending = true;
            printf("[BIRTHDAY] %u test\n", n);
        } else puts("[BIRTHDAY] usage: bday-test 1..15");
    }
    else if (!strcmp(line, "play") && arg) {
        static char path[300];                      // play N (library position, see `tracks`) or play PATH
        int n = isdigit((unsigned char)arg[0]) ? atoi(arg) : 0;
        if (n >= 1 && n <= (int)lib.ntrack) lib_track_path(&lib, (unsigned)n - 1u, path, sizeof path);
        else snprintf(path, sizeof path, "%s", arg);
        music_close();                              // a test file replaces the music player
        if (!sd_ok) puts("[MP3] card not ready (sd)");
        else if (!play_file(path)) printf("[PLAY] cannot play %s\n", path);
    } else if (!strcmp(line, "wav") && arg) { music_close(); if (!player_wav(arg)) puts("[WAV] cannot play (missing file or format)"); }
    else if (!strcmp(line, "tone")) {                  // tone [Hz [rate]]: continuous sine at the music volume, `stop` ends it
        unsigned hz = 440, rate = 44100;
        if (arg) sscanf(arg, "%u %u", &hz, &rate);
        if (hz < 20) hz = 440;
        if (rate < 8000 || rate > 48000) rate = 44100;
        music_close(); chime.on = false;
        audio_out_volume(settings.volume);
        // 46875 Hz is the one rate near 44.1 kHz whose I2S clock divides 150 MHz exactly (divider 25):
        // a test for jitter from the fractional PIO divider
        printf("[I2S] PIO clock divider %.4f\n", (double)clock_get_hz(clk_sys) / (double)(rate * 128u));
        player_tone(hz, rate);
    } else if (!strcmp(line, "iso")) {                 // iso [display|leds|wifi on|off]: crackle diagnosis
        char what[12] = "", how[4] = "";
        if (arg && sscanf(arg, "%11s %3s", what, how) == 2) {
            bool on = !strcmp(how, "on");
            if (!strcmp(what, "display")) iso_display = on;
            else if (!strcmp(what, "leds")) { iso_leds = on; if (on) { leds_fill(0, 0, 0); leds_show(); } }
            else if (!strcmp(what, "wifi") && radio_ok) {
                iso_wifi = on;
                if (on) { cyw43_arch_lwip_begin(); cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA); cyw43_arch_lwip_end(); }
            } else puts("[ISO] usage: iso display|leds|wifi on|off");
        }
        printf("[ISO] switched off: display %s, LEDs %s, Wi-Fi %s (`iso X off` brings it back)\n", iso_display ? "yes" : "no",
               iso_leds ? "yes" : "no", iso_wifi ? "yes" : "no");
    }
    else if (!strcmp(line, "sd-load") && arg) {     // sd-load on|off: card traffic during `tone` or `bell`
        sd_load = !strcmp(arg, "on");
        printf("[ISO] sd-load %s\n", sd_load ? "on (card sectors read continuously while the tone plays)" : "off");
    } else if (!strcmp(line, "pad-drive") && arg) {   // pad-drive spi|i2s 2|4|8|12 [fast]: pin drive strength
        char grp[8] = ""; unsigned ma = 4; char fast[8] = "";
        int n = sscanf(arg, "%7s %u %7s", grp, &ma, fast);
        enum gpio_drive_strength d = ma <= 2 ? GPIO_DRIVE_STRENGTH_2MA : ma <= 4 ? GPIO_DRIVE_STRENGTH_4MA :
                                     ma <= 8 ? GPIO_DRIVE_STRENGTH_8MA : GPIO_DRIVE_STRENGTH_12MA;
        enum gpio_slew_rate sr = n == 3 && !strcmp(fast, "fast") ? GPIO_SLEW_RATE_FAST : GPIO_SLEW_RATE_SLOW;
        const uint *pins = !strcmp(grp, "spi") ? spi_pins : !strcmp(grp, "i2s") ? i2s_pins : NULL;
        unsigned count = pins == spi_pins ? COUNT_OF(spi_pins) : COUNT_OF(i2s_pins);
        if (n < 2 || !pins) puts("[ISO] usage: pad-drive spi|i2s 2|4|8|12 [fast]");
        else {
            pads_set(pins, count, d, sr);
            printf("[ISO] %s pins: %u mA, %s edges (until restart)\n", grp, ma <= 2 ? 2 : ma <= 4 ? 4 : ma <= 8 ? 8 : 12,
                   sr == GPIO_SLEW_RATE_FAST ? "fast" : "slow");
        }
    }
    else if (!strcmp(line, "wav-check") && arg) { music_close(); chime.on = false; player_wav_check(arg); }
    else if (!strcmp(line, "bell")) {                 // bell [N]: the built-in bell, no card involved
        int n = arg ? atoi(arg) : 3;
        music_close(); chime.on = false;
        audio_out_volume(settings.chime_volume);
        player_bell((unsigned)(n < 1 ? 1 : n > 12 ? 12 : n), 2500);
    }
    else if (!strcmp(line, "stop")) { music_close(); chime.on = chime.preview = false; player_stop(); }
    else if (!strcmp(line, "vol") && arg) { int v = atoi(arg); settings.volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v); show_volume(); }
    else if (!strcmp(line, "flip") && arg) { settings.oled_flip = !strcmp(arg, "on"); ssd1322_flip(settings.oled_flip); }
    else if (!strcmp(line, "contrast") && arg) { settings.oled_contrast = (uint8_t)atoi(arg); shown_contrast = -1; }
    else if (!strcmp(line, "touch") && arg) {
        settings.touch_polarity = !strcmp(arg, "normal") ? TOUCH_NORMAL : !strcmp(arg, "inverted") ? TOUCH_INVERTED : TOUCH_AUTO;
        inputs_set_polarity((touch_polarity_t)settings.touch_polarity);
    } else if (!strcmp(line, "led") && arg) {
        unsigned r, g, b;
        if (sscanf(arg, "%u %u %u", &r, &g, &b) == 3) {   // held until led-off (0.14.1)
            led_usb = true; led_usb_rgb = (sig_rgb_t){(uint8_t)r, (uint8_t)g, (uint8_t)b};
            leds_fill((uint8_t)r, (uint8_t)g, (uint8_t)b); leds_show();
            printf("[LED] %u %u %u held until led-off, brightness %u / 255\n", r, g, b, leds_get_brightness());
        }
    } else if (!strcmp(line, "led-off")) { led_usb = false; leds_fill(0, 0, 0); leds_show(); puts("[LED] signals again"); }
    else if (!strcmp(line, "led-bright") && arg) {          // level 0..20 (0.14.0; was percent)
        unsigned l = (unsigned)atoi(arg);
        settings.led_level = (uint8_t)(l > LED_LEVELS ? LED_LEVELS : l); shown_led = -1;
        leds_brightness(led_level_value[settings.led_level]); leds_show();   // seen at once (night: until the next check)
        printf("[LED] day level %u (%u / 255)\n", settings.led_level, led_level_value[settings.led_level]);
    }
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
    boot_ms = 0;                                   // time since boot is the uptime already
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
    i18n_set((ui_lang_t)settings.ui_lang);
    fb_font_pixel(!settings.font_smooth);
    char version_line[48];
    snprintf(version_line, sizeof version_line, T(T_VERSION), G2_FIRMWARE_VERSION);
    ui_splash(CLOCK_DEVICE_MODEL, version_line);

    // Radio first: cyw43_arch_init loads the chip firmware and blocks (742 ms gap in the bring-up test).
    radio_ok = cyw43_arch_init() == PICO_OK;
    network_time_init(radio_ok);
#ifdef G2_ENABLE_BT
    if (radio_ok) { bt_held = true; clock_a2dp_boot_hold(true); bt_main_result = btstack_main(0, NULL); printf("[BT] btstack_main=%d\n", bt_main_result); bt_boot(); }   // Bluetooth speakers (0.9.0, as G1)
#endif
    net_boot(to_ms_since_boot(get_absolute_time()));    // home networks or the clock's own (0.10.0)
    wifi_watch_until_ms = to_ms_since_boot(get_absolute_time()) + 60000u;

    bme280_init();
    inputs_init((touch_polarity_t)settings.touch_polarity);
    audio_out_init();
    pads_set(spi_pins, COUNT_OF(spi_pins), GPIO_DRIVE_STRENGTH_2MA, GPIO_SLEW_RATE_SLOW);   // see pads_set()
    pads_set(i2s_pins, COUNT_OF(i2s_pins), GPIO_DRIVE_STRENGTH_2MA, GPIO_SLEW_RATE_SLOW);
    audio_out_volume(settings.volume);
    leds_init();
    mic_init();                                             // INMP441, on only in Check → Микрофон (0.14.9)
    leds_brightness(led_level_value[settings.led_level]);
    sd_start();
    for (unsigned i = 0; i < G2_TIMER_COUNT; ++i) g2_timer_init(&timers[i], settings.timer_s[i]);
    g2_alarms_init(&alarms);

    settings_loaded = loaded;

    uint64_t next_frame = 0;
    speech_set_has(say_has);                                // whole recordings where the pack has them (0.13.10)
    speech_set_sync(say_sync);                              // the grammar of the pack found (1.1.0)
    speech_set_exact(settings.exact_hour != 0);             // "ровно" after a whole hour (0.14.7)
    for (;;) {
        {                                                   // `perf`: the longest pass of this loop (0.13.4)
            uint64_t t = time_us_64();
            if (perf_pass_t0 && t - perf_pass_t0 > perf_loop_max_us) {
                perf_loop_max_us = (uint32_t)(t - perf_pass_t0);
                memcpy(perf_worst, perf_cur, sizeof perf_worst);    // what that pass was made of (0.13.5)
            }
            memset(perf_cur, 0, sizeof perf_cur);
            perf_pass_t0 = t;
        }
        uint64_t now = to_ms_since_boot(get_absolute_time());
        static bool terminal;
#if LIB_PICO_STDIO_USB
        bool connected = stdio_usb_connected();
#else
        bool connected = true;
#endif
        if (connected && !terminal) { sleep_ms(100); banner(); help(); }
        terminal = connected;
        PERF_PART(PS_SERIAL, poll_serial());
        input_event_t ev;
        PERF_PART(PS_INPUT, while (inputs_poll(&ev)) handle_input(&ev));
        // Commands and keys stamp their own times (alarm-test, bday-test, snooze); take the loop
        // time after them so no stamp lies in the future (0.3.0 compared a later stamp with an
        // earlier `now`: the unsigned difference wrapped and a test alarm was "missed" at once).
        now = to_ms_since_boot(get_absolute_time());
        PERF_PART(PS_PLAYER, player_service());
        PERF_PART(PS_ALARMS, alarms_service(now));
        PERF_PART(PS_TIMERS, timers_service(now));
        PERF_PART(PS_MUSIC, music_service(now));
        PERF_PART(PS_CHIME, chime_service(now));
        PERF_PART(PS_SAY, say_service());
        PERF_PART(PS_TEST, test_service(now));
        vc_service(now);
        PERF_PART(PS_BT, bt_service(now));
        PERF_PART(PS_NET, net_service(now));
        PERF_PART(PS_WEB_CMD, web_command());
        {                                                   // page data, each part timed (0.13.6)
            uint64_t t0 = time_us_64();
            web_publish(now);
            uint64_t t1 = time_us_64();
            web_publish_settings(now);
            uint64_t t2 = time_us_64();
            web_publish_tracks();
            uint64_t t3 = time_us_64();
            uint32_t part[3] = {(uint32_t)(t1 - t0), (uint32_t)(t2 - t1), (uint32_t)(t3 - t2)};
            for (int k = 0; k < 3; ++k) if (part[k] > perf_pub_max_us[k]) perf_pub_max_us[k] = part[k];
            uint32_t d = (uint32_t)(t3 - t0);
            perf_cur[PS_WEB_PUB] += d; if (d > perf_part_max[PS_WEB_PUB]) perf_part_max[PS_WEB_PUB] = d;
        }
        PERF_PART(PS_PLAYER, player_service());            // sound first: top the queue up between heavy parts (0.13.6)
        PERF_PART(PS_SD_LOAD, sd_load_service());
        PERF_PART(PS_VOLUME, apply_volume(now));
        uint64_t ntp_t0 = time_us_64();
        if (radio_ok && !iso_wifi) {
            ds1302_datetime_t local;
            if (network_time_service(now, true, true, &local)) {
                bool ok = apply_network_time(&local);
                network_time_applied(ok);
                if (sync_watch_until_ms) sync_result(ok);
            }
            sync_watch(now);
        }
        {
            uint32_t d = (uint32_t)(time_us_64() - ntp_t0);
            perf_cur[PS_NTP] += d; if (d > perf_part_max[PS_NTP]) perf_part_max[PS_NTP] = d;
        }
        static uint64_t next_colon;
        if (!iso_display && now >= next_colon && now < next_frame) { next_colon = now + 40u; PERF_PART(PS_COLON, ui_clock_colon_tick(now)); }
        PERF_PART(PS_PLAYER, player_service());            // again before a frame (0.13.6)
        uint64_t frame_t0 = time_us_64();
        bool framed = false;
        if (now >= next_frame && iso_display) next_frame = now + 250u;   // no display traffic
        else if (now >= next_frame) {
            framed = true;
            next_frame = now + (ui_overlay_active(now) || screen != SCREEN_HOME || finished_index() >= 0 ||
                                alarms.ringing >= 0 ? 100u : 250u);
            view.rtc_ok = rtc_read_local(&view.local, &view.rtc_osf);
            refresh_climate(now);
            update_network_text(now);
            view.network = network_text;
            update_status_view(now);
            static char playing[32], music_line[32];
            if (mp.on) {
                bool p = mp.paused || player_paused();
                uint32_t el = music_playing_now() ? player_position_s() : 0;
                // position in the play list (the name does not fit the column)
                snprintf(playing, sizeof playing, "\uE002 %u/%u %s", mp.play.pos + 1u, mp.play.count, p ? "||" : "");
                snprintf(music_line, sizeof music_line, "\uE002 %u/%u %s%lu:%02lu", mp.play.pos + 1u, mp.play.count, p ? "|| " : "",
                         (unsigned long)(el / 60u), (unsigned long)(el % 60u));
            }
            view.playing = mp.on ? playing : NULL;
            view.music_line = mp.on ? music_line : NULL;
            view.clock_face = settings.clock_face;
            view.quiet = quiet_active(&quiet);
            update_alarm_view();
            for (unsigned i = 0; i < G2_TIMER_COUNT; ++i)
                view.timers[i] = (ui_timer_t){timers[i].state, g2_timer_remaining_s(&timers[i], now), timers[i].started_s, timers[i].duration_s};
            draw(now);
        }
        if (framed) {
            uint32_t d = (uint32_t)(time_us_64() - frame_t0);
            perf_cur[PS_FRAME] += d; if (d > perf_part_max[PS_FRAME]) perf_part_max[PS_FRAME] = d;
        }
    }
}
