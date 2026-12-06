#include "wifi_direct.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/cyw43_arch.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "dhcpserver.h"
#include "wifi_scan.h"

// Callbacks run in the lwIP context (cyw43 background); the main loop takes the lwIP lock
// (cyw43_arch_lwip_begin/end) when it publishes the view or takes a request.
static bool active, server_ready;
static dhcp_server_t dhcp;
static struct udp_pcb *dns_pcb;
static wd_view_t view;
static wd_request_t pending;
static wifi_scan_t scan;
static bool scan_owned;
static uint64_t scan_deadline_ms;
static uint32_t served;
static char clock_json[WD_CLOCK_JSON] = "{}";
static void wd_lock(void);                      // cyw43_arch_lwip_begin, timed (0.13.6)
static char command[WD_COMMAND];
static uint32_t command_id;                     // the page's number for it (0.13.2), handed to the main loop

// ---- the page: web/index.html, gzip-compressed at build time into web_page.h (0.12.0) -------------
#include "web_page.h"                         // web_page_gz[], web_page_gz_len

// ---- small helpers --------------------------------------------------------------------------------
static int hex_digit(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}
static bool decode_hex(const char *text, size_t length, char *out, size_t maximum) {   // as G1 phone_wifi_decode
    if (length % 2u || length / 2u > maximum) return false;
    for (size_t i = 0; i < length; i += 2) {
        int a = hex_digit(text[i]), b = hex_digit(text[i + 1]);
        if (a < 0 || b < 0) return false;
        unsigned byte = (unsigned)(a * 16 + b);
        if (byte < 32u) return false;                    // no NUL or control bytes (UTF-8 bytes are fine)
        out[i / 2] = (char)byte;
    }
    out[length / 2] = 0;
    return true;
}
bool wd_hex_text(const char *hex, char *out, size_t maximum) { return decode_hex(hex, strlen(hex), out, maximum); }
// "SSIDHEX PASSWORDHEX" or "SSIDHEX -" (open network)
static bool decode_net(const char *body, wd_net_t *n) {
    memset(n, 0, sizeof *n);
    const char *sp = strchr(body, ' ');
    if (!sp || sp == body || !decode_hex(body, (size_t)(sp - body), n->ssid, 32)) return false;
    const char *key = sp + 1;
    if (!strcmp(key, "-")) return true;
    size_t len = strlen(key);
    return len >= 16u && decode_hex(key, len, n->password, 64);
}
// JSON string: quotes, backslash and control bytes escaped; other bytes (UTF-8) as they are.
int wd_json_str(char *out, size_t cap, const char *s) {
    size_t o = 0;
    if (cap < 3) return -1;
    out[o++] = '"';
    for (; *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (o + 7 >= cap) return -1;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 32u) o += (size_t)snprintf(out + o, cap - o, "\\u%04x", c);
        else out[o++] = (char)c;
    }
    out[o++] = '"'; out[o] = 0;
    return (int)o;
}
static int state_json(char *out, size_t cap) {
    static const char *const results[] = {"none", "testing", "ok", "failed", "full"};
    char a[80], r[80], s0[80], s1[80];
    if (wd_json_str(a, sizeof a, view.ap_ssid) < 0 || wd_json_str(r, sizeof r, view.result_ssid) < 0 ||
        wd_json_str(s0, sizeof s0, view.saved[0]) < 0 || wd_json_str(s1, sizeof s1, view.saved[1]) < 0) return -1;
    int n = snprintf(out, cap, "{\"direct\":%s,\"ap\":%s,\"version\":\"%s\",\"saved\":[%s,%s],\"current\":%u,\"connected\":%d,\"joining\":%d,\"result\":\"%s\",\"result_ssid\":%s,"
                     "\"scanning\":%s,\"scan\":[", view.direct ? "true" : "false", a, view.version, s0, s1, view.current, view.connected, view.joining,
                     results[view.result <= WD_RESULT_FULL ? view.result : 0], r, scan.active ? "true" : "false");
    for (unsigned i = 0; i < scan.count && n > 0 && (size_t)n < cap; ++i) {
        char e[80];
        if (wd_json_str(e, sizeof e, scan.entries[i].ssid) < 0) continue;
        n += snprintf(out + n, cap - (size_t)n, "%s{\"ssid\":%s,\"rssi\":%d,\"open\":%s}", i ? "," : "", e,
                      scan.entries[i].rssi, scan.entries[i].auth == 0 ? "true" : "false");
    }
    if (n > 0 && (size_t)n < cap) n += snprintf(out + n, cap - (size_t)n, "]}");
    return n > 0 && (size_t)n < cap ? n : -1;
}

// ---- Wi-Fi scan (from the page) -------------------------------------------------------------------
static int scan_result(void *env, const cyw43_ev_scan_result_t *r) {
    (void)env;
    if (r) wifi_scan_add(&scan, r->ssid, r->ssid_len, r->rssi, (uint8_t)r->auth_mode);
    return 0;
}
static void scan_start_locked(uint64_t now) {
    if (scan.active || (scan_owned && cyw43_wifi_scan_active(&cyw43_state))) return;
    wifi_scan_begin(&scan);
    cyw43_wifi_scan_options_t options = {0};
    int rc = cyw43_wifi_scan(&cyw43_state, &options, NULL, scan_result);
    scan_owned = rc == 0;
    scan_deadline_ms = now + 15000u;
    if (rc) wifi_scan_finish(&scan, WIFI_SCAN_FAILED);
    printf("[WIFI-DIRECT] scan %s\n", rc ? "failed" : "started");
}
void wd_service(uint64_t now) {
    if (!scan_owned) return;
    wd_lock();
    if (!cyw43_wifi_scan_active(&cyw43_state)) {
        if (scan.active) { wifi_scan_finish(&scan, WIFI_SCAN_DONE); printf("[WIFI-DIRECT] scan done: %u networks\n", scan.count); }
        scan_owned = false;
    } else if (scan.active && now >= scan_deadline_ms) wifi_scan_finish(&scan, WIFI_SCAN_TIMEOUT);
    cyw43_arch_lwip_end();
}

// ---- HTTP: one request per connection, answered and closed -----------------------------------------
// Answers longer than the TCP send buffer (the page, the settings, track lists) go out piece by piece
// from the sent callback. The big JSON buffers are not rewritten while a connection still sends them.
#define HTTP_CONNS 6                            // 0.12.2: 4; browsers also open spare connections
#define HTTP_BUF 768
typedef struct {
    struct tcp_pcb *pcb; uint16_t len; bool used, closing;
    uint8_t age;                                // poll ticks (1 s) since accepted or since the last data
    const uint8_t *tx; uint32_t tx_left; int *tx_ref;     // body still to send; reference to release
    char buf[HTTP_BUF + 1];
} http_conn_t;
static http_conn_t conns[HTTP_CONNS];
static char out[2600];                          // small JSON answers (copied into lwIP)
static char settings_json[WD_SETTINGS_JSON] = "{}";
static char tracks_json[WD_TRACKS_JSON] = "{}";
static int settings_refs, tracks_refs;          // connections still sending them
static int tracks_wanted = -2;                  // collection asked for by the page (-1 = all music)
static int tracks_have = -3;                    // collection in tracks_json

static void http_release(http_conn_t *c) {
    if (c->tx_ref) { --*c->tx_ref; c->tx_ref = NULL; }
    c->tx = NULL; c->tx_left = 0;
}
static void http_free(http_conn_t *c) {
    http_release(c);
    if (c->pcb) {
        tcp_arg(c->pcb, NULL); tcp_recv(c->pcb, NULL); tcp_err(c->pcb, NULL); tcp_sent(c->pcb, NULL); tcp_poll(c->pcb, NULL, 0);
        if (tcp_close(c->pcb) != ERR_OK) tcp_abort(c->pcb);
    }
    c->pcb = NULL; c->used = false; c->len = 0; c->closing = false;
}
static void http_push(http_conn_t *c) {          // as much of the body as the send buffer takes
    while (c->tx_left) {
        u16_t room = tcp_sndbuf(c->pcb);
        if (room > 1400u) room = 1400u;
        if (!room || tcp_sndqueuelen(c->pcb) >= TCP_SND_QUEUELEN - 1) break;
        u16_t part = (u16_t)(c->tx_left < room ? c->tx_left : room);
        if (tcp_write(c->pcb, c->tx, part, 0) != ERR_OK) break;    // no copy: static or reference-held
        c->tx += part; c->tx_left -= part;
    }
    tcp_output(c->pcb);
    if (!c->tx_left) http_release(c);
}
static err_t http_sent(void *arg, struct tcp_pcb *pcb, u16_t len) {
    http_conn_t *c = arg;
    (void)pcb; (void)len;
    if (!c || !c->pcb) return ERR_OK;
    c->age = 0;
    if (c->tx_left) http_push(c);
    if (!c->tx_left && c->closing && tcp_sndqueuelen(c->pcb) == 0) http_free(c);
    return ERR_OK;
}
static void send_body(http_conn_t *c, const char *type, const void *body, uint32_t len, bool gzip, int *ref) {
    char head[220];
    int h = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lu\r\n%s"
                     "Cache-Control: no-store\r\nConnection: close\r\n\r\n", type, (unsigned long)len,
                     gzip ? "Content-Encoding: gzip\r\n" : "");
    if (h <= 0 || tcp_sndbuf(c->pcb) < (u16_t)h || tcp_write(c->pcb, head, (u16_t)h, TCP_WRITE_FLAG_COPY) != ERR_OK) {
        printf("[WIFI-DIRECT] no room to answer, closing\n");      // the page asks again (0.13.2, audit 1)
        return;                                                   // no body without its header
    }
    c->tx = body; c->tx_left = len;
    c->tx_ref = ref; if (ref) ++*ref;
    tcp_sent(c->pcb, http_sent);
    http_push(c);
}
static void send_json(http_conn_t *c, const char *json) {
    char head[160];
    size_t len = strlen(json);
    int h = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: %u\r\n"
                     "Cache-Control: no-store\r\nConnection: close\r\n\r\n", (unsigned)len);
    // Both parts or nothing (0.13.2, audit 1): without room the connection is closed and the page asks
    // again, instead of a header without its body. A body cut by a later failure is caught by the length.
    if (h <= 0 || (size_t)h + len > tcp_sndbuf(c->pcb) || tcp_sndqueuelen(c->pcb) + 4u > TCP_SND_QUEUELEN) {
        printf("[WIFI-DIRECT] no room to answer, closing\n");
        return;
    }
    if (tcp_write(c->pcb, head, (u16_t)h, TCP_WRITE_FLAG_COPY) != ERR_OK ||
        tcp_write(c->pcb, json, (u16_t)len, TCP_WRITE_FLAG_COPY) != ERR_OK) printf("[WIFI-DIRECT] answer cut (memory)\n");
    tcp_output(c->pcb);
}
static void redirect(http_conn_t *c) {
    static const char r[] = "HTTP/1.1 302 Found\r\nLocation: http://" WD_AP_ADDRESS "/\r\nContent-Length: 0\r\n"
                            "Connection: close\r\n\r\n";
    tcp_write(c->pcb, r, sizeof r - 1u, 0);
    tcp_output(c->pcb);
}
static void handle(http_conn_t *c, const char *method, const char *path, const char *query, const char *host, const char *body) {
    ++served;
    bool post = !strcmp(method, "POST");
    if (strcmp(path, "/api/clock") && strcmp(path, "/api/state"))      // the page polls these every 1 and 5 s
        printf("[WIFI-DIRECT] %s %s%s\n", method, path, host[0] && strcmp(host, WD_AP_ADDRESS) ? " (other host)" : "");
    // On the clock's network a phone checking for Internet asks for another host: sending it to the
    // clock's address makes the phone show the page as a sign-in page (0.10.1).
    if (active && host[0] && strcmp(host, WD_AP_ADDRESS)) { redirect(c); return; }
    if (!strcmp(path, "/api/state")) {
        if (state_json(out, sizeof out) < 0) snprintf(out, sizeof out, "{\"error\":\"too long\"}");
        send_json(c, out);
    } else if (post && !strcmp(path, "/api/scan")) {
        scan_start_locked(to_ms_since_boot(get_absolute_time()));
        send_json(c, "{\"ok\":true}");
    } else if (post && !strcmp(path, "/api/add")) {
        wd_net_t n;
        if (pending.kind != WD_REQ_NONE || view.result == WD_RESULT_TESTING) send_json(c, "{\"ok\":false,\"error\":\"busy\"}");
        else if (!decode_net(body, &n)) send_json(c, "{\"ok\":false,\"error\":\"name or password\"}");
        else {
            pending = (wd_request_t){WD_REQ_ADD, n, 0};
            memset(&n, 0, sizeof n);
            send_json(c, "{\"ok\":true}");
        }
    } else if (post && !strcmp(path, "/api/forget")) {
        unsigned slot = (unsigned)atoi(body);
        if (slot < 1u || slot > WD_SAVED || pending.kind != WD_REQ_NONE) send_json(c, "{\"ok\":false,\"error\":\"slot\"}");
        else { pending = (wd_request_t){WD_REQ_FORGET, {{0}, {0}}, slot - 1u}; send_json(c, "{\"ok\":true}"); }
    } else if (!strcmp(path, "/api/clock")) send_json(c, clock_json);
    else if (!strcmp(path, "/api/settings")) send_body(c, "application/json", settings_json, (uint32_t)strlen(settings_json), false, &settings_refs);
    else if (!strcmp(path, "/api/tracks")) {           // ?c=N (collection index, -1 all music)
        int coll = query && !strncmp(query, "c=", 2) ? atoi(query + 2) : -1;
        tracks_wanted = coll;
        if (tracks_have == coll && tracks_json[0] == '{' && tracks_json[1] != '}')
            send_body(c, "application/json", tracks_json, (uint32_t)strlen(tracks_json), false, &tracks_refs);
        else send_json(c, "{\"pending\":true}");
    }
    else if (post && !strcmp(path, "/api/cmd")) {
        // "#ID text" (0.13.2, audit 4): the page repeats a command whose answer it did not get; an ID
        // already taken is answered "ok" again without running the command twice.
        static uint32_t seen[16];
        static unsigned seen_at;
        uint32_t id = 0;
        if (body[0] == '#') {
            char *e;
            id = (uint32_t)strtoul(body + 1, &e, 10);
            body = *e == ' ' ? e + 1 : e;
            for (unsigned k = 0; id && k < 16u; ++k)
                if (seen[k] == id) { send_json(c, "{\"ok\":true,\"again\":true}"); return; }
        }
        size_t n = strlen(body);
        bool ok = n > 0 && n < sizeof command && !command[0];
        for (size_t i = 0; ok && i < n; ++i) if ((unsigned char)body[i] < 32u || (unsigned char)body[i] > 126u) ok = false;
        if (ok) { memcpy(command, body, n + 1); command_id = id; if (id) { seen[seen_at] = id; seen_at = (seen_at + 1u) % 16u; } }
        send_json(c, ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"busy or not valid\"}");
    } else send_body(c, "text/html; charset=utf-8", web_page_gz, web_page_gz_len, true, NULL);   // any other path: the page
}
static void http_try(http_conn_t *c) {
    char *end = strstr(c->buf, "\r\n\r\n");
    if (!end) { if (c->len >= HTTP_BUF) http_free(c); return; }
    char *body = end + 4;
    unsigned need = 0;
    char *cl = strstr(c->buf, "Content-Length:");
    if (!cl) cl = strstr(c->buf, "content-length:");
    if (cl && cl < end) need = (unsigned)atoi(cl + 15);
    if (need > HTTP_BUF) { http_free(c); return; }
    if ((unsigned)(c->buf + c->len - body) < need) { if (c->len >= HTTP_BUF) http_free(c); return; }
    body[need] = 0;
    char method[8] = {0}, path[48] = {0};
    if (sscanf(c->buf, "%7s %47s", method, path) != 2) { http_free(c); return; }
    char *q = strchr(path, '?');
    if (q) *q++ = 0;
    char host[48] = {0};
    char *h = strstr(c->buf, "\r\nHost:");
    if (!h) h = strstr(c->buf, "\r\nhost:");
    if (h && h < end) {
        h += 7;
        while (*h == ' ') ++h;
        unsigned k = 0;
        while (k < sizeof host - 1u && h[k] && h[k] != '\r' && h[k] != ':') { host[k] = h[k]; ++k; }
    }
    handle(c, method, path, q, host, body);
    memset(c->buf, 0, sizeof c->buf);              // a password may have been in it
    c->len = 0;
    if (c->tx_left) c->closing = true;             // http_sent closes when all is sent
    else http_free(c);
}
static err_t http_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
    http_conn_t *c = arg;
    if (!c) { if (p) pbuf_free(p); tcp_abort(pcb); return ERR_ABRT; }
    if (!p) { http_free(c); return ERR_OK; }
    if (err == ERR_OK) {
        uint16_t room = (uint16_t)(HTTP_BUF - c->len);
        uint16_t n = p->tot_len < room ? p->tot_len : room;
        pbuf_copy_partial(p, c->buf + c->len, n, 0);
        c->len = (uint16_t)(c->len + n);
        c->age = 0;
        c->buf[c->len] = 0;
        tcp_recved(pcb, p->tot_len);
    }
    pbuf_free(p);
    if (c->pcb && !c->closing) http_try(c);
    return ERR_OK;
}
static void http_err(void *arg, err_t err) {
    http_conn_t *c = arg;
    (void)err;
    if (c) { http_release(c); c->pcb = NULL; c->used = false; c->len = 0; c->closing = false; }   // the pcb is gone
}
// 0.12.2: a connection that brings no complete request within 3 s (browsers open spare connections and
// keep them idle) or does not take its answer within 15 s is closed, so it cannot hold a place: with all
// places held, new requests were refused and the page showed "Reconnecting".
static err_t http_poll(void *arg, struct tcp_pcb *pcb) {
    http_conn_t *c = arg;
    if (!c) { tcp_abort(pcb); return ERR_ABRT; }
    ++c->age;
    if (c->age > (c->closing ? 15u : 3u)) {
        http_release(c);
        tcp_arg(pcb, NULL); tcp_recv(pcb, NULL); tcp_err(pcb, NULL); tcp_sent(pcb, NULL); tcp_poll(pcb, NULL, 0);
        c->pcb = NULL; c->used = false; c->len = 0; c->closing = false;
        tcp_abort(pcb);
        return ERR_ABRT;
    }
    return ERR_OK;
}
static err_t http_accept(void *arg, struct tcp_pcb *pcb, err_t err) {
    (void)arg;
    if (err != ERR_OK || !pcb) return ERR_VAL;
    http_conn_t *c = NULL;
    for (unsigned i = 0; i < HTTP_CONNS; ++i) if (!conns[i].used) { c = &conns[i]; break; }
    if (!c) { tcp_abort(pcb); return ERR_ABRT; }
    memset(c, 0, sizeof *c);
    c->used = true; c->pcb = pcb;
    tcp_arg(pcb, c); tcp_recv(pcb, http_recv); tcp_err(pcb, http_err); tcp_poll(pcb, http_poll, 2);
    return ERR_OK;
}

// ---- DNS: every name is the clock (phones then open the page as a sign-in page) -------------------
static void dns_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port) {
    (void)arg;
    uint8_t q[300];
    uint16_t len = p->tot_len < sizeof q - 16u ? p->tot_len : 0;
    if (len >= 12u) pbuf_copy_partial(p, q, len, 0);
    pbuf_free(p);
    if (len < 12u || (q[2] & 0x80u) || q[4] != 0 || q[5] != 1) return;   // one question, a query
    uint16_t i = 12;
    while (i < len && q[i]) i = (uint16_t)(i + q[i] + 1u);              // the name
    if (i + 5u > len) return;
    uint16_t qtype = (uint16_t)(q[i + 1] << 8 | q[i + 2]);
    uint16_t end = (uint16_t)(i + 5u);
    q[2] = 0x81; q[3] = 0x80;                                              // response, recursion available
    q[6] = 0; q[7] = qtype == 1u ? 1 : 0;                                  // one answer for A, none otherwise
    q[8] = q[9] = q[10] = q[11] = 0;
    if (qtype == 1u) {
        static const uint8_t answer[16] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1};
        memcpy(q + end, answer, sizeof answer);
        end = (uint16_t)(end + sizeof answer);
    }
    struct pbuf *r = pbuf_alloc(PBUF_TRANSPORT, end, PBUF_RAM);
    if (!r) return;
    memcpy(r->payload, q, end);
    udp_sendto(pcb, r, addr, port);
    pbuf_free(r);
}

// ---- access point ----------------------------------------------------------------------------------
void wd_init(void) {
    wd_lock();
    struct tcp_pcb *l = tcp_new_ip_type(IPADDR_TYPE_ANY);
    if (l && tcp_bind(l, IP_ANY_TYPE, 80) == ERR_OK) {
        struct tcp_pcb *lp = tcp_listen_with_backlog(l, HTTP_CONNS);
        if (lp) { tcp_accept(lp, http_accept); server_ready = true; }
        else tcp_close(l);
    } else if (l) tcp_close(l);
    cyw43_arch_lwip_end();
    printf("[WIFI-DIRECT] web server %s\n", server_ready ? "ready on port 80" : "FAILED");
}

bool wd_start(const char *ap_ssid, const char *password) {
    if (active) return true;
    wd_lock();
    cyw43_arch_disable_sta_mode();
    cyw43_arch_enable_ap_mode(ap_ssid, password, CYW43_AUTH_WPA2_AES_PSK);
    struct netif *ap = &cyw43_state.netif[CYW43_ITF_AP];
    ip_addr_t ip, mask;
    IP4_ADDR(ip_2_ip4(&ip), 192, 168, 4, 1);
    IP4_ADDR(ip_2_ip4(&mask), 255, 255, 255, 0);
    dhcp_server_init(&dhcp, ap, &ip, &mask);       // cyw43 gives the AP interface 192.168.4.1/24
    dns_pcb = udp_new();
    if (dns_pcb && udp_bind(dns_pcb, IP_ANY_TYPE, 53) == ERR_OK) udp_recv(dns_pcb, dns_recv, NULL);
    else if (dns_pcb) { udp_remove(dns_pcb); dns_pcb = NULL; }
    active = dhcp.udp != NULL;
    cyw43_arch_lwip_end();
    printf("[WIFI-DIRECT] access point %s (name and password on the clock screen), page http://%s\n",
           active ? "started" : "FAILED", WD_AP_ADDRESS);
    if (!active) wd_stop();
    return active;
}

void wd_stop(void) {
    wd_lock();
    for (unsigned i = 0; i < HTTP_CONNS; ++i) if (conns[i].used) http_free(&conns[i]);
    if (dns_pcb) { udp_remove(dns_pcb); dns_pcb = NULL; }
    if (dhcp.udp) dhcp_server_deinit(&dhcp);
    memset(&dhcp, 0, sizeof dhcp);
    cyw43_arch_disable_ap_mode();
    cyw43_arch_enable_sta_mode();
    bool was = active;
    active = false;
    cyw43_arch_lwip_end();
    if (was) puts("[WIFI-DIRECT] access point stopped");
}

bool wd_active(void) { return active; }

unsigned wd_clients(void) {
    if (!active) return 0;
    // With no MAC buffer the driver reports the maximum (10), not the phones connected (0.10.0 bug).
    static uint8_t macs[10 * 6];
    int n = 10;
    wd_lock();
    cyw43_wifi_ap_get_stas(&cyw43_state, &n, macs);
    cyw43_arch_lwip_end();
    return n > 0 ? (unsigned)n : 0u;
}

void wd_publish(const wd_view_t *v) {
    wd_lock();
    view = *v;
    cyw43_arch_lwip_end();
}

bool wd_take_request(wd_request_t *r) {
    wd_lock();
    bool got = pending.kind != WD_REQ_NONE;
    if (got) { *r = pending; memset(&pending, 0, sizeof pending); }
    cyw43_arch_lwip_end();
    return got;
}

uint32_t wd_requests(void) { return served; }

// Time the main loop waits for the network lock (0.13.6, `perf`): the Wi-Fi/Bluetooth worker holds it
// while it runs.
static uint32_t lock_max_us;
static void wd_lock(void) {
    uint64_t t0 = time_us_64();
    cyw43_arch_lwip_begin();
    uint32_t us = (uint32_t)(time_us_64() - t0);
    if (us > lock_max_us) lock_max_us = us;
}
uint32_t wd_lock_max_us(bool reset) { uint32_t v = lock_max_us; if (reset) lock_max_us = 0; return v; }

void wd_publish_clock(const char *json) {
    wd_lock();
    snprintf(clock_json, sizeof clock_json, "%s", json);
    cyw43_arch_lwip_end();
}
bool wd_publish_settings(const char *json) {
    wd_lock();
    bool ok = settings_refs == 0;
    if (ok) snprintf(settings_json, sizeof settings_json, "%s", json);
    cyw43_arch_lwip_end();
    return ok;
}
int wd_tracks_wanted(void) {
    wd_lock();
    int w = tracks_wanted == tracks_have ? -2 : tracks_wanted;
    cyw43_arch_lwip_end();
    return w;
}
bool wd_publish_tracks(int coll, const char *json) {
    wd_lock();
    bool ok = tracks_refs == 0;
    if (ok) { snprintf(tracks_json, sizeof tracks_json, "%s", json); tracks_have = coll; }
    cyw43_arch_lwip_end();
    return ok;
}
bool wd_take_command(char *out, unsigned size, uint32_t *id) {
    wd_lock();
    bool got = command[0] != 0;
    if (got) { snprintf(out, size, "%s", command); command[0] = 0; if (id) *id = command_id; }
    cyw43_arch_lwip_end();
    return got;
}
