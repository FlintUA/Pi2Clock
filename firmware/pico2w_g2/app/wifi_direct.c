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
static char command[WD_COMMAND];

// ---- the page (Russian; the clock's menu language is not followed yet) ---------------------------
static const char page[] =
"<!DOCTYPE html><html lang=\"ru\"><head><meta charset=\"utf-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Pi2Clock G2</title><style>"
"body{font:16px system-ui,sans-serif;margin:0;padding:0 16px 24px;max-width:520px;background:#f6f6f4;color:#222}"
"nav{display:flex;gap:4px;position:sticky;top:0;background:#f6f6f4;padding:12px 0 8px}"
"nav button{flex:1;background:#e4e4e0;color:#222}nav button.on{background:#1f5fa8;color:#fff}"
"h1{font-size:13px;color:#666;font-weight:normal;margin:8px 0 0}h2{font-size:16px;margin:20px 0 8px}.m{color:#666;font-size:14px}"
"#tm{font-size:56px;font-weight:600;letter-spacing:1px;margin:4px 0 0;font-variant-numeric:tabular-nums}"
"ul{list-style:none;padding:0;margin:0}li,.card{background:#fff;border:1px solid #ddd;border-radius:6px;padding:10px;margin:6px 0}"
"li{display:flex;justify-content:space-between;align-items:center;gap:8px}li.c{cursor:pointer}"
".row{display:flex;gap:6px;flex-wrap:wrap;align-items:center;margin-top:8px}.big{font-size:28px;font-variant-numeric:tabular-nums}"
"input{font:inherit;width:100%;box-sizing:border-box;padding:10px;border:1px solid #bbb;border-radius:6px;margin:4px 0 10px}"
"input[type=range]{padding:0;border:0}input.n{width:5em;margin:0}"
"button{font:inherit;padding:10px 14px;border:0;border-radius:6px;background:#1f5fa8;color:#fff}"
"button.s{background:#ddd;color:#222;padding:8px 12px}button.w{background:#b3261e}#r{padding:10px;border-radius:6px;margin:12px 0;display:none}"
".ok{background:#dff3df}.bad{background:#f7dede}.wait{background:#fff4d0}.ring{background:#f7dede;border-color:#b3261e}</style></head><body>"
"<nav><button id=\"t0\" class=\"on\" onclick=\"tab(0)\">Часы</button><button id=\"t1\" onclick=\"tab(1)\">Wi-Fi</button></nav>"
"<div id=\"p0\"><h1>Pi2Clock G2</h1><div id=\"tm\">--:--</div><div class=\"m\" id=\"dt\"></div>"
"<div id=\"ring\"></div>"
"<h2>Таймеры</h2><div id=\"tmr\"></div>"
"<h2>Музыка</h2><div class=\"card\" id=\"mu\"></div>"
"<h2>Громкость</h2><div class=\"card\"><div>Часы <b id=\"vv\"></b></div><input type=\"range\" id=\"vol\" min=\"0\" max=\"100\" step=\"2\" onchange=\"cmd('vol '+this.value)\">"
"<div id=\"bvw\"><div>Колонка <b id=\"bv\"></b></div><input type=\"range\" id=\"bvol\" min=\"0\" max=\"30\" onchange=\"cmd('btvol '+this.value)\"></div></div></div>"
"<div id=\"p1\" style=\"display:none\"><h1>Pi2Clock G2: домашний Wi-Fi</h1><div class=\"m\" id=\"v\"></div><div id=\"r\"></div>"
"<h2>Сохранённые сети</h2><ul id=\"saved\"></ul>"
"<h2>Добавить сеть</h2><button class=\"s\" id=\"sb\" onclick=\"scan()\">Найти сети</button><ul id=\"found\"></ul>"
"<label>Имя сети<input id=\"ss\" autocomplete=\"off\" autocapitalize=\"none\"></label>"
"<label>Пароль<input id=\"pw\" type=\"password\" autocomplete=\"off\"></label>"
"<button onclick=\"add()\">Сохранить и подключить</button>"
"<p class=\"m\">Часы проверят подключение (до 45 секунд). Если получится — сеть сохранится и часы останутся в ней. "
"Если нет — часы вернутся туда, где были. Телефон при этом может потерять связь с часами: подключитесь снова и обновите страницу.</p></div>"
"<script>"
"var T=0,busy=0;function $(i){return document.getElementById(i)}"
"function hx(s){return Array.from(new TextEncoder().encode(s)).map(b=>b.toString(16).padStart(2,'0')).join('')}"
"function el(t,x,c){var e=document.createElement(t);e.textContent=x;if(c)e.className=c;return e}"
"function btn(x,c,f){var b=el('button',x,c);b.onclick=f;return b}"
"async function post(u,b){var r=await fetch(u,{method:'POST',body:b});return r.json()}"
"async function cmd(c){busy=1;try{await post('/api/cmd',c)}catch(e){}busy=0;setTimeout(clk,300)}"
"function mmss(s){var h=Math.floor(s/3600),m=Math.floor(s/60)%60,x=s%60;return (h?h+':'+String(m).padStart(2,'0'):m)+':'+String(x).padStart(2,'0')}"
"function tab(i){T=i;[0,1].forEach(function(k){$('p'+k).style.display=k==i?'':'none';$('t'+k).className=k==i?'on':''});if(i)load();else clk()}"
"var SN={stopped:'остановлен',running:'идёт',paused:'пауза',finished:'готово!'};"
"async function clk(){if(T||busy)return;var s;try{s=await (await fetch('/api/clock')).json()}catch(e){return}"
"$('tm').textContent=s.time||'--:--';$('dt').textContent=[s.date,s.climate].filter(Boolean).join(' · ')+(s.alarm?' · будильник '+s.alarm:'');"
"var r=$('ring');r.innerHTML='';if(s.ringing){var d=el('div','','card ring');d.append(el('div','Будильник '+s.ringing+' звонит','big'));"
"var w=el('div','','row');w.append(btn('Стоп','w',function(){cmd('alarm stop')}),btn('Отложить','s',function(){cmd('alarm snooze')}));d.append(w);r.append(d)}"
"var t=$('tmr');if(!t.contains(document.activeElement)){t.innerHTML='';s.timers.forEach(function(x,i){var d=el('div','','card'+(x.state=='finished'?' ring':''));"
"d.append(el('div','Т'+(i+1)+': '+mmss(x.left)+' — '+SN[x.state],'big'));var w=el('div','','row');"
"if(x.state=='finished')w.append(btn('Стоп','w',function(){cmd('timer ack')}));"
"else{w.append(btn(x.state=='running'?'Пауза':'Старт','',function(){cmd('timer '+(i+1)+' toggle')}),btn('Сброс','s',function(){cmd('timer '+(i+1)+' reset')}));"
"if(x.state=='stopped'){var n=el('input','');n.type='number';n.min=0;n.max=1439;n.value=Math.round(x.dur/60);n.className='n';"
"w.append(n,el('span','мин'),btn('Задать','s',function(){cmd('timer '+(i+1)+' set '+Math.max(0,parseInt(n.value||0))*60)}))}}"
"d.append(w);t.append(d)})}"
"var m=$('mu'),u=s.music;m.innerHTML='';if(!u.on){m.append(el('div','Плеер закрыт','m'));var w0=el('div','','row');w0.append(btn('Открыть и играть','',function(){cmd('music open')}));m.append(w0)}"
"else{m.append(el('div',(u.playing?'▶ ':'‖ ')+u.title));m.append(el('div',u.coll+' · '+u.pos+' / '+u.count+(u.out?' · '+u.out:''),'m'));"
"var w1=el('div','','row');w1.append(btn('⏮','s',function(){cmd('music prev')}),btn(u.playing?'Пауза':'Играть','',function(){cmd('music toggle')}),"
"btn('⏭','s',function(){cmd('music next')}),btn('Закрыть','s',function(){cmd('music close')}));m.append(w1)}"
"if(document.activeElement!=$('vol'))$('vol').value=s.vol;$('vv').textContent=s.vol+' %';"
"$('bvw').style.display=s.bt?'':'none';if(s.bt){if(document.activeElement!=$('bvol'))$('bvol').value=s.btvol;$('bv').textContent=s.bt+', '+s.btvol+' / 30'}}"
"function show(s){var r=$('r'),m={testing:['wait','Проверяю подключение к «'+s.result_ssid+'»…'],"
"ok:['ok','Подключено к «'+s.result_ssid+'». Сеть сохранена.'],failed:['bad','Не удалось подключиться к «'+s.result_ssid+'». Проверьте пароль.'],"
"full:['bad','Уже сохранены две сети: сначала забудьте одну.']}[s.result];r.style.display=m?'block':'none';if(m){r.className=m[0];r.textContent=m[1]}}"
"async function load(){if(!T)return;var s=await (await fetch('/api/state')).json();$('v').textContent=(s.direct?'Сеть часов '+s.ap:'Часы в домашней сети')+', версия '+s.version;"
"var u=$('saved');u.innerHTML='';s.saved.forEach(function(n,i){if(!n)return;var li=el('li','');li.append(el('span',n+(i==s.current?' (основная)':'')));"
"li.append(btn('Забыть','s',async function(){if(confirm('Забыть «'+n+'»?')){await post('/api/forget',''+(i+1));load()}}));u.append(li)});"
"if(!u.children.length)u.append(el('li','Нет сохранённых сетей'));show(s);"
"var f=$('found');f.innerHTML='';s.scan.forEach(function(n){var li=el('li','','c');li.append(el('span',n.ssid));"
"li.append(el('span',n.rssi+' дБм'+(n.open?', открытая':'')));li.onclick=function(){$('ss').value=n.ssid;$('pw').focus()};f.append(li)});"
"$('sb').textContent=s.scanning?'Поиск…':'Найти сети';if(s.scanning)setTimeout(load,1500)}"
"async function scan(){await post('/api/scan','');setTimeout(load,1500)}"
"async function add(){var s=$('ss').value,p=$('pw').value;"
"if(!s){alert('Введите имя сети');return}if(p&&p.length<8){alert('Пароль Wi-Fi не короче 8 знаков');return}"
"var r=await post('/api/add',hx(s)+' '+(p?hx(p):'-'));if(r.ok){$('pw').value='';load()}else alert('Не принято: '+r.error)}"
"clk();setInterval(clk,1000);setInterval(load,5000)</script></body></html>";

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
    int n = snprintf(out, cap, "{\"direct\":%s,\"ap\":%s,\"version\":\"%s\",\"saved\":[%s,%s],\"current\":%u,\"result\":\"%s\",\"result_ssid\":%s,"
                     "\"scanning\":%s,\"scan\":[", view.direct ? "true" : "false", a, view.version, s0, s1, view.current,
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
    cyw43_arch_lwip_begin();
    if (!cyw43_wifi_scan_active(&cyw43_state)) {
        if (scan.active) { wifi_scan_finish(&scan, WIFI_SCAN_DONE); printf("[WIFI-DIRECT] scan done: %u networks\n", scan.count); }
        scan_owned = false;
    } else if (scan.active && now >= scan_deadline_ms) wifi_scan_finish(&scan, WIFI_SCAN_TIMEOUT);
    cyw43_arch_lwip_end();
}

// ---- HTTP: one request per connection, answered and closed ----------------------------------------
#define HTTP_CONNS 4
#define HTTP_BUF 768
typedef struct { struct tcp_pcb *pcb; uint16_t len; bool used; char buf[HTTP_BUF + 1]; } http_conn_t;
static http_conn_t conns[HTTP_CONNS];
static char out[2600];                          // JSON answers (the page is sent from flash)

static void http_free(http_conn_t *c) {
    if (c->pcb) {
        tcp_arg(c->pcb, NULL); tcp_recv(c->pcb, NULL); tcp_err(c->pcb, NULL);
        if (tcp_close(c->pcb) != ERR_OK) tcp_abort(c->pcb);
    }
    c->pcb = NULL; c->used = false; c->len = 0;
}
static void send_text(http_conn_t *c, const char *status, const char *type, const char *body, size_t len) {
    char head[200];
    int h = snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nCache-Control: no-store\r\n"
                     "Connection: close\r\n\r\n", status, type, (unsigned)len);
    tcp_write(c->pcb, head, (u16_t)h, TCP_WRITE_FLAG_COPY);
    size_t off = 0;
    while (off < len) {                       // the page fits the send buffer (TCP_SND_BUF 8 x MSS)
        u16_t part = (u16_t)(len - off > 1400u ? 1400u : len - off);
        if (tcp_write(c->pcb, body + off, part, 0) != ERR_OK) break;   // body is static: no copy
        off += part;
    }
    tcp_output(c->pcb);
}
static void send_json(http_conn_t *c, const char *json) {
    char head[160];
    size_t len = strlen(json);
    int h = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: %u\r\n"
                     "Cache-Control: no-store\r\nConnection: close\r\n\r\n", (unsigned)len);
    tcp_write(c->pcb, head, (u16_t)h, TCP_WRITE_FLAG_COPY);
    tcp_write(c->pcb, json, (u16_t)len, TCP_WRITE_FLAG_COPY);
    tcp_output(c->pcb);
}
static void redirect(http_conn_t *c) {
    static const char r[] = "HTTP/1.1 302 Found\r\nLocation: http://" WD_AP_ADDRESS "/\r\nContent-Length: 0\r\n"
                            "Connection: close\r\n\r\n";
    tcp_write(c->pcb, r, sizeof r - 1u, 0);
    tcp_output(c->pcb);
}
static void handle(http_conn_t *c, const char *method, const char *path, const char *host, const char *body) {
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
    else if (post && !strcmp(path, "/api/cmd")) {
        size_t n = strlen(body);
        bool ok = n > 0 && n < sizeof command && !command[0];
        for (size_t i = 0; ok && i < n; ++i) if ((unsigned char)body[i] < 32u || (unsigned char)body[i] > 126u) ok = false;
        if (ok) memcpy(command, body, n + 1);
        send_json(c, ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"busy or not valid\"}");
    } else send_text(c, "200 OK", "text/html; charset=utf-8", page, sizeof page - 1u);   // any other path: the page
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
    if (q) *q = 0;
    char host[48] = {0};
    char *h = strstr(c->buf, "\r\nHost:");
    if (!h) h = strstr(c->buf, "\r\nhost:");
    if (h && h < end) {
        h += 7;
        while (*h == ' ') ++h;
        unsigned k = 0;
        while (k < sizeof host - 1u && h[k] && h[k] != '\r' && h[k] != ':') { host[k] = h[k]; ++k; }
    }
    handle(c, method, path, host, body);
    memset(c->buf, 0, sizeof c->buf);              // a password may have been in it
    http_free(c);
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
        c->buf[c->len] = 0;
        tcp_recved(pcb, p->tot_len);
    }
    pbuf_free(p);
    if (c->pcb) http_try(c);
    return ERR_OK;
}
static void http_err(void *arg, err_t err) {
    http_conn_t *c = arg;
    (void)err;
    if (c) { c->pcb = NULL; c->used = false; c->len = 0; }    // the pcb is already gone
}
static err_t http_accept(void *arg, struct tcp_pcb *pcb, err_t err) {
    (void)arg;
    if (err != ERR_OK || !pcb) return ERR_VAL;
    http_conn_t *c = NULL;
    for (unsigned i = 0; i < HTTP_CONNS; ++i) if (!conns[i].used) { c = &conns[i]; break; }
    if (!c) { tcp_abort(pcb); return ERR_ABRT; }
    memset(c, 0, sizeof *c);
    c->used = true; c->pcb = pcb;
    tcp_arg(pcb, c); tcp_recv(pcb, http_recv); tcp_err(pcb, http_err);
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
    cyw43_arch_lwip_begin();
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
    cyw43_arch_lwip_begin();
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
    cyw43_arch_lwip_begin();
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
    cyw43_arch_lwip_begin();
    cyw43_wifi_ap_get_stas(&cyw43_state, &n, macs);
    cyw43_arch_lwip_end();
    return n > 0 ? (unsigned)n : 0u;
}

void wd_publish(const wd_view_t *v) {
    cyw43_arch_lwip_begin();
    view = *v;
    cyw43_arch_lwip_end();
}

bool wd_take_request(wd_request_t *r) {
    cyw43_arch_lwip_begin();
    bool got = pending.kind != WD_REQ_NONE;
    if (got) { *r = pending; memset(&pending, 0, sizeof pending); }
    cyw43_arch_lwip_end();
    return got;
}

uint32_t wd_requests(void) { return served; }

void wd_publish_clock(const char *json) {
    cyw43_arch_lwip_begin();
    snprintf(clock_json, sizeof clock_json, "%s", json);
    cyw43_arch_lwip_end();
}
bool wd_take_command(char *out, unsigned size) {
    cyw43_arch_lwip_begin();
    bool got = command[0] != 0;
    if (got) { snprintf(out, size, "%s", command); command[0] = 0; }
    cyw43_arch_lwip_end();
    return got;
}
