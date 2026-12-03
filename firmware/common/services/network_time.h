#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "clock_datetime.h"
typedef enum {
    NETWORK_HOME_OFFLINE, NETWORK_HOME_UNCONFIGURED, NETWORK_HOME_SUSPENDED,
    NETWORK_HOME_WAIT_IDLE, NETWORK_HOME_CONNECTING, NETWORK_HOME_ADDRESS,
    NETWORK_HOME_RETRY, NETWORK_HOME_READY
} network_home_state_t;
typedef struct {
    network_home_state_t state;
    uint32_t seconds;
} network_home_status_t;
network_home_status_t network_time_home_status(uint64_t now_ms);
typedef struct {
    bool available, configured, sampled, synced, pending, requesting, retry, failed;
    uint32_t sample_age, sync_age;
    int offset;
} network_reference_status_t;
network_reference_status_t network_time_reference_status(uint64_t now_ms);
void network_time_init(bool radio_ready);
void network_time_configure(const char *ssid, const char *password);
void network_time_request(void);
// Drop stale pending reference data after an explicit RTC edit; hourly sync remains enabled.
void network_time_manual_adjusted(void);
void network_time_status(void);
#if defined(CLOCK_ENABLE_PHONE_WEB) || defined(CLOCK_ENABLE_DIRECT_WIFI)
void network_time_suspend_home(bool suspended);
#endif
// Network callbacks only stage time. RTC updates are returned to the idle main loop.
bool network_time_service(uint64_t now_ms, bool idle, bool join_allowed, ds1302_datetime_t *local);
void network_time_applied(bool success);
bool network_time_is_dst_change(void);

// Requires an attempted join since configure/resume; excludes an old cached link.
bool network_time_connection_ready(void);

void network_time_configure_profiles(const char *main_ssid,const char *main_key,const char *backup_ssid,const char *backup_key);
// Remap a validated, live candidate without dropping its connection.
void network_time_adopt_profiles(const char *main_ssid,const char *main_key,const char *backup_ssid,const char *backup_key,unsigned connected);
const char *network_time_ssid(void);
unsigned network_time_profile_index(void);

// Restore normal fallback policy, trying the previous live profile first.
void network_time_configure_profiles_from(const char *s0,const char *p0,const char *s1,const char *p1,unsigned first);
