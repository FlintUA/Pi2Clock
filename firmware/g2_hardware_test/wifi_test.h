#pragma once
#include <stdbool.h>

// Wi-Fi load for the audio test: join a network (credentials in RAM only), a small
// HTTP server that sends a 64 KB page per request, and an optional UDP broadcast stream.
bool wifi_test_init(void);                          // cyw43 + lwIP; false if the radio fails
void wifi_test_scan(void);
bool wifi_test_join(const char *ssid, const char *password);
void wifi_test_load(unsigned kbytes_per_second);    // UDP broadcast to port 9 (discard); 0 = off
void wifi_test_off(void);
void wifi_test_service(void);                       // call from the main loop
void wifi_test_report(void);
bool wifi_test_connected(void);
const char *wifi_test_ip(void);
