#include "wifi_test.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/pbuf.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/netif.h"

#define PAGE_BYTES (64u * 1024u)

static bool radio_ok, joined;
static char ip_text[16];
static unsigned load_kbps;
static uint64_t load_next_us;
static uint32_t udp_packets, udp_failed, http_pages, http_bytes;
static struct udp_pcb *udp;
static struct tcp_pcb *http_listener;

typedef struct { uint32_t left; bool header_sent, used; } http_conn_t;
// lwIP callbacks run in interrupt context here: no malloc, a fixed pool instead.
static http_conn_t conns[4];
static http_conn_t *conn_new(void) {
    for (unsigned i = 0; i < 4; ++i) if (!conns[i].used) { conns[i] = (http_conn_t){PAGE_BYTES, false, true}; return &conns[i]; }
    return NULL;
}
static void conn_free(http_conn_t *c) { if (c) c->used = false; }

bool wifi_test_init(void) {
    if (radio_ok) return true;
    if (cyw43_arch_init()) { puts("[WIFI] cyw43 init failed"); return false; }
    cyw43_arch_enable_sta_mode();
    radio_ok = true;
    puts("[WIFI] radio ready (station mode)");
    return true;
}

static int scan_result(void *env, const cyw43_ev_scan_result_t *r) {
    (void)env;
    if (r) printf("[WIFI]   %-32.*s ch %2u RSSI %d\n", r->ssid_len, r->ssid, r->channel, r->rssi);
    return 0;
}

void wifi_test_scan(void) {
    if (!wifi_test_init()) return;
    cyw43_wifi_scan_options_t opts = {0};
    if (cyw43_wifi_scan(&cyw43_state, &opts, NULL, scan_result)) { puts("[WIFI] scan failed to start"); return; }
    puts("[WIFI] scanning (results follow)...");
    // Scanning runs in the background; the audio keeps playing.
    absolute_time_t until = make_timeout_time_ms(8000);
    extern void player_service(void);
    while (cyw43_wifi_scan_active(&cyw43_state) && absolute_time_diff_us(get_absolute_time(), until) > 0) {
        player_service();
        sleep_us(500);
    }
    puts("[WIFI] scan done");
}

static err_t http_sent(void *arg, struct tcp_pcb *pcb, u16_t len);

static void http_push(http_conn_t *c, struct tcp_pcb *pcb) {
    static const char header[] = "HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\n";
    if (!c->header_sent) {
        if (tcp_write(pcb, header, sizeof header - 1, 0) != ERR_OK) return;
        c->header_sent = true;
    }
    static char chunk[1024];
    if (!chunk[0]) for (unsigned i = 0; i < sizeof chunk; ++i) chunk[i] = (i % 64 == 63) ? '\n' : (char)('A' + i % 26);
    while (c->left && tcp_sndbuf(pcb) >= 1) {
        u16_t n = (u16_t)(c->left < sizeof chunk ? c->left : sizeof chunk);
        if (n > tcp_sndbuf(pcb)) n = tcp_sndbuf(pcb);
        if (tcp_write(pcb, chunk, n, 0) != ERR_OK) break;
        c->left -= n; http_bytes += n;
    }
    tcp_output(pcb);
    if (!c->left) {
        ++http_pages;
        tcp_sent(pcb, NULL); tcp_recv(pcb, NULL); tcp_arg(pcb, NULL);
        conn_free(c);
        tcp_close(pcb);
    }
}

static err_t http_sent(void *arg, struct tcp_pcb *pcb, u16_t len) {
    (void)len;
    if (arg) http_push((http_conn_t *)arg, pcb);
    return ERR_OK;
}

static err_t http_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
    (void)err;
    if (!p) { conn_free(arg); tcp_arg(pcb, NULL); tcp_close(pcb); return ERR_OK; }
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    http_conn_t *c = arg;
    if (c && !c->header_sent) http_push(c, pcb);
    return ERR_OK;
}

static void http_err(void *arg, err_t err) { (void)err; conn_free(arg); }

static err_t http_accept(void *arg, struct tcp_pcb *pcb, err_t err) {
    (void)arg;
    if (err != ERR_OK || !pcb) return ERR_VAL;
    http_conn_t *c = conn_new();
    if (!c) { tcp_abort(pcb); return ERR_ABRT; }
    tcp_arg(pcb, c);
    tcp_recv(pcb, http_recv);
    tcp_sent(pcb, http_sent);
    tcp_err(pcb, http_err);
    return ERR_OK;
}

bool wifi_test_join(const char *ssid, const char *password) {
    if (!wifi_test_init()) return false;
    printf("[WIFI] joining \"%s\" ...\n", ssid);
    int rc = cyw43_arch_wifi_connect_async(ssid, password, password && password[0] ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN);
    if (rc) { printf("[WIFI] connect start failed %d\n", rc); return false; }
    absolute_time_t until = make_timeout_time_ms(20000);
    extern void player_service(void);
    int status;
    while ((status = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA)) != CYW43_LINK_UP &&
           status >= 0 && absolute_time_diff_us(get_absolute_time(), until) > 0) {
        player_service();
        sleep_us(500);
    }
    if (status != CYW43_LINK_UP) { printf("[WIFI] join failed, link status %d (-1 fail, -2 no net, -3 bad auth)\n", status); return false; }
    cyw43_arch_lwip_begin();
    snprintf(ip_text, sizeof ip_text, "%s", ip4addr_ntoa(netif_ip4_addr(netif_default)));
    if (!http_listener) {
        struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_V4);
        if (pcb && tcp_bind(pcb, IP_ANY_TYPE, 80) == ERR_OK) {
            http_listener = tcp_listen(pcb);
            tcp_accept(http_listener, http_accept);
        }
    }
    if (!udp) udp = udp_new();
    cyw43_arch_lwip_end();
    joined = true;
    printf("[WIFI] connected, IP %s; open http://%s/ on a phone (64 KB per load)\n", ip_text, ip_text);
    return true;
}

void wifi_test_load(unsigned kbytes_per_second) {
    if (kbytes_per_second && !joined) { puts("[WIFI] join first (wifi-join SSID PASSWORD)"); return; }
    load_kbps = kbytes_per_second > 500 ? 500 : kbytes_per_second;
    load_next_us = time_us_64();
    printf("[WIFI] UDP broadcast load %u KB/s%s\n", load_kbps, load_kbps ? " (port 9, discard)" : " (off)");
}

void wifi_test_off(void) {
    load_kbps = 0;
    if (radio_ok) { cyw43_arch_deinit(); radio_ok = false; joined = false; http_listener = NULL; udp = NULL; }
    puts("[WIFI] radio off");
}

void wifi_test_service(void) {
    if (!joined || !load_kbps || !udp) return;
    uint64_t now = time_us_64();
    // 1 KB packets spread evenly; at most 8 per call to keep the loop short.
    for (int burst = 0; burst < 8 && now >= load_next_us; ++burst) {
        load_next_us += 1000000u / load_kbps;
        cyw43_arch_lwip_begin();
        struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, 1024, PBUF_RAM);
        if (p) {
            memset(p->payload, 0x5A, 1024);
            if (udp_sendto(udp, p, IP_ADDR_BROADCAST, 9) == ERR_OK) ++udp_packets; else ++udp_failed;
            pbuf_free(p);
        } else ++udp_failed;
        cyw43_arch_lwip_end();
    }
    if (now > load_next_us + 1000000u) load_next_us = now;   // never build up a backlog
}

void wifi_test_report(void) {
    if (!radio_ok) { puts("[WIFI] off"); return; }
    int32_t rssi = 0;
    if (joined) cyw43_wifi_get_rssi(&cyw43_state, &rssi);
    printf("[WIFI] %s%s RSSI %ld dBm | UDP %u KB/s: %lu sent, %lu failed | HTTP %lu pages, %lu KB\n",
           joined ? "connected " : "not connected", joined ? ip_text : "", (long)rssi, load_kbps,
           (unsigned long)udp_packets, (unsigned long)udp_failed, (unsigned long)http_pages,
           (unsigned long)(http_bytes / 1024u));
}

bool wifi_test_connected(void) { return joined; }
const char *wifi_test_ip(void) { return ip_text; }
