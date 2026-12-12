#pragma once
// Direct Wi-Fi (G2 0.10.0, as G1's phone page): the clock's own access point with a small web page for a
// phone. The page lists the networks around, adds a home network (name and password) and forgets one;
// the main loop does the connecting. A DNS answer for every name makes phones open the page by
// themselves (captive portal). 0.10.1: the page is also served on the home network (user: as G1, the
// home network is trusted); on the clock's own network only someone who can read its password on the
// screen gets in.
// Never print a network name or password: the log shows "***".
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WD_SAVED 2u                     // home networks (network_time tries both in turn)
#define WD_AP_ADDRESS "192.168.4.1"

typedef struct { char ssid[33], password[65]; } wd_net_t;
typedef enum { WD_RESULT_NONE, WD_RESULT_TESTING, WD_RESULT_OK, WD_RESULT_FAILED, WD_RESULT_FULL } wd_result_t;
typedef enum { WD_REQ_NONE, WD_REQ_ADD, WD_REQ_FORGET } wd_req_kind_t;
typedef struct { wd_req_kind_t kind; wd_net_t net; unsigned slot; } wd_request_t;

// What the page shows; published by the main loop.
typedef struct {
    char ap_ssid[24];
    char saved[WD_SAVED][33];
    unsigned current;                   // saved network the clock uses at home (0/1)
    wd_result_t result;
    char result_ssid[33];
    char version[16];
    bool direct;                        // the clock runs its own network (else: at home)
    int connected;                      // saved network the clock is connected to now (0/1), -1 none (0.13.1)
    int joining;                        // saved network being tried now (0/1), -1 none
} wd_view_t;

void wd_init(void);                                       // once, after cyw43_arch_init(); the web server
bool wd_start(const char *ap_ssid, const char *password);  // access point, DHCP, DNS (home Wi-Fi suspended)
void wd_stop(void);                                       // back to the home network
bool wd_active(void);
unsigned wd_clients(void);                                // phones connected to the access point
void wd_publish(const wd_view_t *view);
bool wd_take_request(wd_request_t *request);              // from the page, for the main loop
void wd_service(uint64_t now_ms);                         // scan timeout
uint32_t wd_requests(void);                               // diagnostics: HTTP requests served

// 0.11.0, the clock on the page (part 1: overview, timers, alarm, player, volume). The main loop
// publishes the state as JSON every second and carries out the commands ("timer 1 toggle", ...).
#define WD_CLOCK_JSON 2048u              // 0.15.4: + the voice commands (about 300)
#define WD_COMMAND 96u                  // 0.12.3: names in hex (64 before)
void wd_publish_clock(const char *json);
uint32_t wd_lock_max_us(bool reset);   // longest wait for the network lock (0.13.6, perf)
bool wd_take_command(char *out, unsigned size, uint32_t *id);   // id: the page's number, 0 without one
int wd_json_str(char *out, size_t cap, const char *s);
bool wd_hex_text(const char *hex, char *out, size_t maximum);   // UTF-8 text sent as hex; no control bytes
// 0.12.0: the settings (alarms, birthdays, speakers, collections...) and the tracks of one collection,
// published by the main loop; refused (false) while a connection still sends the previous text.
#define WD_SETTINGS_JSON 8192u                  // 0.12.3: names (6 KB before)
#define WD_TRACKS_JSON 12288u
bool wd_publish_settings(const char *json);
int wd_tracks_wanted(void);                               // collection the page asked for, -2 none (-1 all music)
bool wd_publish_tracks(int coll, const char *json);      // quoted JSON string; -1 when it does not fit
