// portal.c -- Orvo's little web server (port 80) + captive-portal DNS for first-run setup.
//
//   GET  /                 setup page / dashboard (portal.html, gzip, one self-contained page)
//   GET  /status           JSON: wifi, ip, Home Assistant connection, current face, fw version
//   GET|POST /face?e=<name>[&hold=<s>]   show a face (hold default 8 s, 0 = until next command)
//   GET  /faces            JSON list of accepted face names
//   GET  /scan             JSON: nearby Wi-Fi networks
//   POST /wifi             form: ssid=<..>&pass=<..>  (urlencoded; any characters) -> save + connect
//   POST /setup            open the Orvo-Setup hotspot now
//   GET  /screen           JSON: screen mode status (mode, override, schedule, photos, calendar)
//   GET|POST /screen?mode=face|photos|calendar|normal[&pin=1][&for=<s>][&src=voice]
//            /screen?action=next|prev|pause|resume|toggle_pause|pin|unpin|clear
//   GET|POST /screen/config  JSON settings (slideshow, calendar, schedule rules, time zone, ...)
//   GET|POST /calendar       events pushed by the hub ({now, calendars:[], events:[]}) / read back
//   GET  /photos             JSON list;  POST /photos?name=<file>  raw JPEG body (<= 6 MB)
//   POST /photos/delete?name=<file> (name=* = all);  GET /photo?name=<file>;  POST /photos/show?name=
//   captive probes (/generate_204, /hotspot-detect.html, ...) -> redirect to the setup page
//
// All face changes are queued to the render task (core 1) through app_face_request().
#include "portal.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "app.h"
#include "net.h"
#include "orvo_sat.h"
#include "photos.h"
#include "screen_app.h"
#include "music_app.h"
#include "orvo_music.h"
#include "screen_ui.h"
#include "sdkconfig.h"

static const char *TAG = "portal";
// main/portal.html, gzip -9 at build time (see main/CMakeLists.txt)
extern const uint8_t portal_gz_start[] asm("_binary_portal_html_gz_start");
extern const uint8_t portal_gz_end[] asm("_binary_portal_html_gz_end");

static httpd_handle_t s_srv;
static const char *SETUP_URL = "http://192.168.4.1/";

/* ---------------------------------------------------------------- helpers */
static void url_decode(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '+') *o++ = ' ';
        else if (*s == '%' && s[1] && s[2]) {
            char h[3] = {s[1], s[2], 0};
            char *end;
            long v = strtol(h, &end, 16);
            if (*end == 0) { *o++ = (char)v; s += 2; }
            else *o++ = *s;
        } else *o++ = *s;
    }
    *o = 0;
}

// key from "a=1&b=2" (query string or urlencoded body), decoded. false if missing.
static bool form_get(const char *qs, const char *key, char *out, size_t n)
{
    if (!qs) return false;
    char raw[256];
    if (httpd_query_key_value(qs, key, raw, sizeof(raw)) != ESP_OK) return false;
    url_decode(raw);
    size_t l = strnlen(raw, n - 1);
    memcpy(out, raw, l);
    out[l] = 0;
    return true;
}

static int read_body(httpd_req_t *req, char *buf, size_t n)
{
    size_t want = req->content_len;
    if (want >= n) return -1;
    size_t got = 0;
    while (got < want) {
        int r = httpd_req_recv(req, buf + got, want - got);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) return -1;
        got += r;
    }
    buf[got] = 0;
    return (int)got;
}

static char *get_query(httpd_req_t *req)
{
    size_t n = httpd_req_get_url_query_len(req);
    if (!n) return NULL;
    char *q = malloc(n + 1);
    if (q && httpd_req_get_url_query_str(req, q, n + 1) != ESP_OK) { free(q); q = NULL; }
    return q;
}

static esp_err_t send_json(httpd_req_t *req, cJSON *j, const char *status)
{
    char *txt = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (status) httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_sendstr(req, txt ? txt : "{}");
    free(txt);
    return e;
}

static bool on_setup_ap(void)
{
    net_info_t ni;
    net_get_info(&ni);
    return ni.setup_ap;
}

/* ---------------------------------------------------------------- handlers */
static esp_err_t h_root(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");   // every browser / captive webview accepts gzip
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char *)portal_gz_start, portal_gz_end - portal_gz_start);
}

static esp_err_t h_status(httpd_req_t *req)
{
    net_info_t ni;
    net_get_info(&ni);
    cJSON *j = cJSON_CreateObject();
    cJSON *w = cJSON_AddObjectToObject(j, "wifi");
    cJSON_AddBoolToObject(w, "connected", ni.connected);
    cJSON_AddStringToObject(w, "ssid", ni.ssid);
    cJSON_AddStringToObject(w, "ip", ni.ip);
    if (ni.connected) cJSON_AddNumberToObject(w, "rssi", ni.rssi);
    cJSON_AddBoolToObject(w, "connecting", ni.connecting);
    cJSON_AddNumberToObject(w, "last_reason", ni.last_reason);
    cJSON_AddStringToObject(w, "last_reason_text", ni.last_reason_text ? ni.last_reason_text : "");
    cJSON_AddBoolToObject(w, "provisioned", ni.provisioned);
    cJSON *s = cJSON_AddObjectToObject(j, "setup");
    cJSON_AddBoolToObject(s, "hotspot", ni.setup_ap);
    cJSON_AddBoolToObject(s, "hotspot_failed", ni.setup_ap_failed);
    cJSON_AddStringToObject(s, "ssid", ni.setup_ssid);
    cJSON_AddBoolToObject(s, "open", ni.setup_ap_open);
    cJSON_AddStringToObject(s, "url", SETUP_URL);
    cJSON_AddStringToObject(j, "ip", ni.ip);
    cJSON *h = cJSON_AddObjectToObject(j, "ha");
    cJSON_AddBoolToObject(h, "connected", orvo_sat_connected());
    cJSON_AddBoolToObject(h, "streaming", orvo_sat_streaming());
    cJSON_AddNumberToObject(h, "timers", orvo_sat_active_timers());
    cJSON_AddNumberToObject(h, "wyoming_port", CONFIG_ORVO_SAT_PORT);
    cJSON_AddStringToObject(j, "face", face_expr_name(app_face_current()));
    cJSON_AddStringToObject(j, "name", CONFIG_ORVO_SAT_NAME);
    cJSON_AddStringToObject(j, "hostname", CONFIG_ORVO_HOSTNAME ".local");
    cJSON_AddStringToObject(j, "fw", esp_app_get_description()->version);
    cJSON_AddNumberToObject(j, "uptime_s", (double)(esp_timer_get_time() / 1000000));
    return send_json(req, j, NULL);
}

static esp_err_t h_faces(httpd_req_t *req)
{
    cJSON *j = cJSON_CreateObject();
    cJSON *a = cJSON_AddArrayToObject(j, "faces");
    for (int i = 0; i < EXPR_COUNT; i++)
        cJSON_AddItemToArray(a, cJSON_CreateString(i == EXPR_DRINKING ? "drink" : face_expr_name((face_expr_t)i)));
    cJSON_AddItemToArray(a, cJSON_CreateString("idle"));
    cJSON_AddStringToObject(j, "current", face_expr_name(app_face_current()));
    return send_json(req, j, NULL);
}

static esp_err_t h_face(httpd_req_t *req)
{
    char name[32] = {0}, hold_s[16] = {0};
    char *q = get_query(req);
    bool have = form_get(q, "e", name, sizeof(name)) || form_get(q, "expression", name, sizeof(name)) ||
                form_get(q, "name", name, sizeof(name));
    form_get(q, "hold", hold_s, sizeof(hold_s));
    free(q);
    if (!have && req->method == HTTP_POST && req->content_len) {
        char body[160];
        if (read_body(req, body, sizeof(body)) > 0) {
            if (body[0] == '{') {                       // also accept JSON {"e":"fierce","hold":5}
                cJSON *b = cJSON_Parse(body);
                cJSON *e = cJSON_GetObjectItem(b, "e");
                if (!cJSON_IsString(e)) e = cJSON_GetObjectItem(b, "expression");
                cJSON *hd = cJSON_GetObjectItem(b, "hold");
                if (cJSON_IsString(e)) { snprintf(name, sizeof(name), "%s", e->valuestring); have = true; }
                if (cJSON_IsNumber(hd)) snprintf(hold_s, sizeof(hold_s), "%g", hd->valuedouble);
                cJSON_Delete(b);
            } else {
                have = form_get(body, "e", name, sizeof(name)) || form_get(body, "expression", name, sizeof(name));
                form_get(body, "hold", hold_s, sizeof(hold_s));
            }
        }
    }
    face_expr_t e;
    cJSON *j = cJSON_CreateObject();
    if (!have || !app_face_parse(name, &e)) {
        cJSON_AddBoolToObject(j, "ok", false);
        cJSON_AddStringToObject(j, "error", have ? "unknown face" : "missing ?e=<face>");
        cJSON_AddStringToObject(j, "faces", app_face_names());
        return send_json(req, j, "400 Bad Request");
    }
    float hold = hold_s[0] ? strtof(hold_s, NULL) : -1.f;
    if (hold_s[0] && hold < 0.f) hold = -1.f;
    bool ok = app_face_request(e, hold, "web /face");
    cJSON_AddBoolToObject(j, "ok", ok);
    cJSON_AddStringToObject(j, "face", e >= EXPR_COUNT ? "idle" : face_expr_name(e));
    cJSON_AddNumberToObject(j, "hold", e >= EXPR_COUNT ? 0 : (hold < 0.f ? 8 : (hold > 3600.f ? 3600 : hold)));
    return send_json(req, j, ok ? NULL : "503 Service Unavailable");
}

static esp_err_t h_scan(httpd_req_t *req)
{
    net_scan_item_t *items = calloc(24, sizeof(*items));
    int n = items ? net_scan(items, 24) : -1;
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", n >= 0);
    cJSON *a = cJSON_AddArrayToObject(j, "networks");
    for (int i = 0; i < n; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "ssid", items[i].ssid);
        cJSON_AddNumberToObject(o, "rssi", items[i].rssi);
        cJSON_AddBoolToObject(o, "secure", items[i].secure);
        cJSON_AddStringToObject(o, "auth", items[i].auth);
        cJSON_AddItemToArray(a, o);
    }
    free(items);
    return send_json(req, j, NULL);
}

static esp_err_t h_wifi(httpd_req_t *req)
{
    char body[512], ssid[40] = {0}, pass[80] = {0};
    if (read_body(req, body, sizeof(body)) < 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body too large");
        return ESP_FAIL;
    }
    form_get(body, "ssid", ssid, sizeof(ssid));
    form_get(body, "pass", pass, sizeof(pass));
    bool json = httpd_req_get_hdr_value_len(req, "X-Orvo") > 0;
    const char *err = NULL;
    size_t sl = strlen(ssid), pl = strlen(pass);
    if (!sl) err = "Pick a network (or type its name).";
    else if (sl > 32) err = "That network name is longer than 32 bytes.";
    else if (pl > 64) err = "Wi-Fi passwords are at most 64 characters.";
    else if (pl && pl < 8) err = "Wi-Fi (WPA) passwords are at least 8 characters.";
    if (!err) net_set_wifi(ssid, pass);
    if (json) {
        cJSON *j = cJSON_CreateObject();
        cJSON_AddBoolToObject(j, "ok", !err);
        if (err) cJSON_AddStringToObject(j, "error", err);
        cJSON_AddStringToObject(j, "ssid", ssid);
        return send_json(req, j, err ? "400 Bad Request" : NULL);
    }
    // no-JavaScript fallback
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_sendstr_chunk(req, "<!doctype html><meta name=viewport content='width=device-width'><body "
                                  "style='font-family:sans-serif;background:#8fcfb8;padding:20px'><h2>");
    httpd_resp_sendstr_chunk(req, err ? err : "Saved! Orvo is connecting now.");
    httpd_resp_sendstr_chunk(req, "</h2><p><a href='/'>Back to Orvo's page</a></p></body>");
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t h_setup(httpd_req_t *req)
{
    net_start_setup("requested from the web page");
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    return send_json(req, j, NULL);
}

static esp_err_t redirect_to_portal(httpd_req_t *req)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", SETUP_URL);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, "Orvo setup", HTTPD_RESP_USE_STRLEN);
}

// OS connectivity checks: on the setup hotspot answer "not the internet" so the phone shows
// the sign-in sheet; on the home network behave like a normal server.
static esp_err_t h_probe(httpd_req_t *req)
{
    if (on_setup_ap()) return redirect_to_portal(req);
    if (strstr(req->uri, "204")) {
        httpd_resp_set_status(req, "204 No Content");
        return httpd_resp_send(req, NULL, 0);
    }
    httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "not found");
    return ESP_OK;
}

static esp_err_t h_404(httpd_req_t *req, httpd_err_code_t err)
{
    if (on_setup_ap()) return redirect_to_portal(req);
    httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Orvo: not found (try / , /status or /face?e=happy)");
    return ESP_FAIL;
}

static esp_err_t h_options(httpd_req_t *req)        // CORS preflight for /face from other pages
{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, NULL, 0);
}


/* ---------------------------------------------------------------- screen modes */
static esp_err_t send_text_json(httpd_req_t *req, char *txt, const char *status)
{
    if (status) httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_sendstr(req, txt ? txt : "{}");
    free(txt);
    return e;
}

static esp_err_t reply(httpd_req_t *req, bool ok, const char *msg)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    cJSON_AddStringToObject(j, ok ? "message" : "error", msg ? msg : "");
    return send_json(req, j, ok ? NULL : "400 Bad Request");
}

// read a whole (JSON) body up to max bytes into a malloc'd string
static char *read_body_alloc(httpd_req_t *req, size_t max)
{
    if (req->content_len == 0 || req->content_len > max) return NULL;
    char *b = malloc(req->content_len + 1);
    if (b && read_body(req, b, req->content_len + 1) < 0) { free(b); b = NULL; }
    return b;
}

static esp_err_t h_screen(httpd_req_t *req)
{
    char mode[24] = {0}, action[24] = {0}, pin[8] = {0}, fors[24] = {0}, src[16] = {0};
    char *q = get_query(req);
    char *body = NULL;
    if (req->method == HTTP_POST && req->content_len && req->content_len < 512) body = read_body_alloc(req, 511);
    const char *srcs[2] = {q, body && body[0] != '{' ? body : NULL};
    for (int i = 0; i < 2; i++) {
        if (!srcs[i]) continue;
        if (!mode[0]) form_get(srcs[i], "mode", mode, sizeof(mode));
        if (!action[0]) form_get(srcs[i], "action", action, sizeof(action));
        if (!pin[0]) form_get(srcs[i], "pin", pin, sizeof(pin));
        if (!fors[0]) form_get(srcs[i], "for", fors, sizeof(fors));
        if (!src[0]) form_get(srcs[i], "src", src, sizeof(src));
    }
    if (body && body[0] == '{') {                      // {"mode":"calendar","pin":true}
        cJSON *b = cJSON_Parse(body);
        const char *v;
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItem(b, "mode")))) snprintf(mode, sizeof(mode), "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItem(b, "action")))) snprintf(action, sizeof(action), "%s", v);
        if ((v = cJSON_GetStringValue(cJSON_GetObjectItem(b, "src")))) snprintf(src, sizeof(src), "%s", v);
        cJSON *p = cJSON_GetObjectItem(b, "pin");
        if (cJSON_IsBool(p)) snprintf(pin, sizeof(pin), "%d", cJSON_IsTrue(p));
        cJSON *f = cJSON_GetObjectItem(b, "for");
        if (cJSON_IsNumber(f)) snprintf(fors, sizeof(fors), "%g", f->valuedouble);
        cJSON_Delete(b);
    }
    free(q);
    free(body);
    if (!mode[0] && !action[0] && !pin[0]) return send_text_json(req, screen_app_status_json(), NULL);
    int pv = !pin[0] ? -1 : (pin[0] == '1' || pin[0] == 't' || pin[0] == 'y' ? 1 : 0);
    char msg[96];
    esp_err_t e = screen_app_command(mode[0] ? mode : NULL, action[0] ? action : NULL, pv, fors[0] ? strtof(fors, NULL) : 0.f,
                                     src[0] ? src : "remote", msg, sizeof(msg));
    return reply(req, e == ESP_OK, msg);
}

static esp_err_t h_screen_cfg_get(httpd_req_t *req) { return send_text_json(req, screen_app_config_json(), NULL); }

static esp_err_t h_screen_cfg_post(httpd_req_t *req)
{
    char *b = read_body_alloc(req, 8192);
    if (!b) return reply(req, false, "send the settings as JSON (max 8 KB)");
    char err[96];
    esp_err_t e = screen_app_config_set(b, err, sizeof(err));
    free(b);
    if (e != ESP_OK) return reply(req, false, err);
    return send_text_json(req, screen_app_config_json(), NULL);
}

/* ---------------------------------------------------------------- music */
// GET /music -> status;  GET /music?cmd=next  or  POST /music  cmd=volume&arg=40 | {"cmd":"seek","arg":-30}
static esp_err_t h_music(httpd_req_t *req)
{
    char cmd[24] = {0}, arg[16] = {0};
    char *q = get_query(req);
    char *body = NULL;
    if (req->method == HTTP_POST && req->content_len && req->content_len < 256) body = read_body_alloc(req, 255);
    const char *srcs[2] = {q, body && body[0] != '{' ? body : NULL};
    for (int i = 0; i < 2; i++) {
        if (!srcs[i]) continue;
        if (!cmd[0]) form_get(srcs[i], "cmd", cmd, sizeof(cmd));
        if (!arg[0]) form_get(srcs[i], "arg", arg, sizeof(arg));
    }
    if (body && body[0] == '{') {
        cJSON *b = cJSON_Parse(body);
        const char *v = cJSON_GetStringValue(cJSON_GetObjectItem(b, "cmd"));
        if (v) snprintf(cmd, sizeof(cmd), "%s", v);
        cJSON *a = cJSON_GetObjectItem(b, "arg");
        if (cJSON_IsNumber(a)) snprintf(arg, sizeof(arg), "%d", a->valueint);
        cJSON_Delete(b);
    }
    free(q);
    free(body);
    if (!cmd[0]) return send_text_json(req, music_app_status_json(), NULL);
    char msg[96];
    esp_err_t e = music_app_command(cmd, arg[0] ? atoi(arg) : 0, msg, sizeof(msg));
    return reply(req, e == ESP_OK, msg);
}

static esp_err_t h_music_cfg_get(httpd_req_t *req) { return send_text_json(req, music_app_config_json(), NULL); }

static esp_err_t h_music_cfg_post(httpd_req_t *req)
{
    char *b = read_body_alloc(req, 1024);
    if (!b) return reply(req, false, "send the settings as JSON");
    char err[96];
    esp_err_t e = music_app_config_set(b, err, sizeof(err));
    free(b);
    if (e != ESP_OK) return reply(req, false, err);
    return send_text_json(req, music_app_config_json(), NULL);
}

// GET /music/art -> the current cover (JPEG), 404 when there is none
static esp_err_t h_music_art(httpd_req_t *req)
{
    const size_t cap = 128 * 1024;
    uint8_t *buf = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
    if (!buf) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "busy");
    uint32_t ver = 0;
    size_t n = orvo_music_art_jpeg(buf, cap, &ver);
    esp_err_t e;
    if (!n) e = httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "no cover");
    else {
        httpd_resp_set_type(req, "image/jpeg");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        e = httpd_resp_send(req, (const char *)buf, n);
    }
    free(buf);
    return e;
}

static esp_err_t h_calendar_get(httpd_req_t *req) { return send_text_json(req, screen_app_calendar_json(), NULL); }

static esp_err_t h_calendar_post(httpd_req_t *req)
{
    char *b = read_body_alloc(req, 96 * 1024);
    if (!b) return reply(req, false, "calendar JSON missing or too big (max 96 KB)");
    char msg[96];
    esp_err_t e = screen_app_calendar_push(b, msg, sizeof(msg));
    free(b);
    return reply(req, e == ESP_OK, msg);
}

static esp_err_t h_photos_list(httpd_req_t *req)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "storage", photos_storage());
    uint64_t tot, fr;
    photos_space(&tot, &fr);
    cJSON_AddNumberToObject(j, "total_bytes", (double)tot);
    cJSON_AddNumberToObject(j, "free_bytes", (double)fr);
    cJSON_AddNumberToObject(j, "max", SUI_SHOW_MAX);
    cJSON *a = cJSON_AddArrayToObject(j, "photos");
    char name[64];
    for (int i = 0; i < photos_count(); i++)
        if (photos_name(i, name, sizeof(name))) cJSON_AddItemToArray(a, cJSON_CreateString(name));
    return send_json(req, j, NULL);
}

static esp_err_t h_photos_upload(httpd_req_t *req)
{
    char name[64] = "photo";
    char *q = get_query(req);
    form_get(q, "name", name, sizeof(name));
    free(q);
    if (req->content_len < 64 || req->content_len > 6 * 1024 * 1024) return reply(req, false, "send one JPEG photo (up to 6 MB)");
    char final[64];
    FILE *f = photos_create(name, final, sizeof(final));
    if (!f) return reply(req, false, strcmp(photos_storage(), "none") ? "Orvo's photo space is full" : "no photo storage (insert a microSD card)");
    char *buf = malloc(8192);
    size_t left = req->content_len, got = 0;
    bool ok = buf != NULL;
    while (ok && left) {
        int r = httpd_req_recv(req, buf, left < 8192 ? left : 8192);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) { ok = false; break; }
        if (got == 0 && (r < 2 || (uint8_t)buf[0] != 0xFF || (uint8_t)buf[1] != 0xD8)) { ok = false; break; }
        if (fwrite(buf, 1, r, f) != (size_t)r) { ok = false; break; }
        got += r;
        left -= r;
    }
    free(buf);
    fclose(f);
    esp_err_t e = photos_commit(final, ok);
    if (e != ESP_OK) return reply(req, false, got == 0 ? "that isn't a JPEG photo" : "upload failed (is the photo space full?)");
    screen_app_photos_changed();
    ESP_LOGI(TAG, "photo saved: %s (%u bytes)", final, (unsigned)got);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    cJSON_AddStringToObject(j, "name", final);
    cJSON_AddNumberToObject(j, "count", photos_count());
    return send_json(req, j, NULL);
}

static esp_err_t h_photos_delete(httpd_req_t *req)
{
    char name[64] = {0};
    char *q = get_query(req);
    form_get(q, "name", name, sizeof(name));
    free(q);
    esp_err_t e = !strcmp(name, "*") ? photos_delete_all() : photos_delete(name);
    if (e == ESP_OK) screen_app_photos_changed();
    return reply(req, e == ESP_OK, e == ESP_OK ? "deleted" : "no such photo");
}

static esp_err_t h_photo_get(httpd_req_t *req)
{
    char name[64] = {0}, path[112];
    char *q = get_query(req);
    form_get(q, "name", name, sizeof(name));
    free(q);
    if (!name[0] || strchr(name, '/') || strstr(name, "..") || photos_find(name) < 0) {
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "no such photo");
        return ESP_FAIL;
    }
    snprintf(path, sizeof(path), "%s/%s", photos_dir(), name);
    FILE *f = fopen(path, "rb");
    if (!f) { httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "no such photo"); return ESP_FAIL; }
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    char *buf = malloc(8192);
    size_t n;
    esp_err_t e = ESP_OK;
    while (buf && (n = fread(buf, 1, 8192, f)) > 0)
        if ((e = httpd_resp_send_chunk(req, buf, n)) != ESP_OK) break;
    free(buf);
    fclose(f);
    if (e == ESP_OK) httpd_resp_send_chunk(req, NULL, 0);
    return e;
}

static esp_err_t h_photos_show(httpd_req_t *req)
{
    char name[64] = {0};
    char *q = get_query(req);
    form_get(q, "name", name, sizeof(name));
    free(q);
    esp_err_t e = screen_app_show_photo(name);
    return reply(req, e == ESP_OK, e == ESP_OK ? "showing it" : "no such photo");
}

/* ---------------------------------------------------------------- DNS catch-all */
static volatile bool s_dns_run;
static TaskHandle_t s_dns_task;

static void dns_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (sock < 0 || bind(sock, (struct sockaddr *)&a, sizeof(a)) < 0) {
        ESP_LOGE(TAG, "DNS: cannot bind UDP 53");
        if (sock >= 0) close(sock);
        s_dns_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    struct timeval tv = {.tv_sec = 1};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ESP_LOGI(TAG, "captive DNS on :53 (every name -> 192.168.4.1)");
    uint8_t buf[512];
    while (s_dns_run) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(sock, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&from, &fl);
        if (n < 12) continue;
        if (buf[2] & 0x80) continue;                         // a response, ignore
        int qd = (buf[4] << 8) | buf[5];
        // walk the first question name
        int p = 12;
        while (p < n && buf[p]) p += buf[p] + 1;
        if (qd < 1 || p + 5 > n) continue;
        int qend = p + 5;                                    // NUL + QTYPE + QCLASS
        int qtype = (buf[p + 1] << 8) | buf[p + 2];
        buf[2] = 0x80 | (buf[2] & 0x01);                     // QR=1, opcode 0, RD copied
        buf[3] = 0x80;                                       // RA=1, RCODE=0
        buf[4] = 0; buf[5] = 1;                              // QDCOUNT=1
        buf[8] = buf[9] = buf[10] = buf[11] = 0;             // NS/AR = 0
        int len = qend;
        if (qtype == 1 /* A */ || qtype == 255 /* ANY */) {
            buf[6] = 0; buf[7] = 1;                          // ANCOUNT=1
            const uint8_t ans[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1};
            memcpy(buf + len, ans, sizeof(ans));
            len += sizeof(ans);
        } else {
            buf[6] = buf[7] = 0;                             // e.g. AAAA: no answer, NOERROR
        }
        sendto(sock, buf, len, 0, (struct sockaddr *)&from, fl);
    }
    close(sock);
    ESP_LOGI(TAG, "captive DNS stopped");
    s_dns_task = NULL;
    vTaskDelete(NULL);
}

void portal_dns_start(void)
{
    if (s_dns_task) { s_dns_run = true; return; }
    s_dns_run = true;
    xTaskCreatePinnedToCore(dns_task, "dns53", 3584, NULL, 4, &s_dns_task, 0);
}

void portal_dns_stop(void) { s_dns_run = false; }

/* ---------------------------------------------------------------- start */
esp_err_t portal_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.ctrl_port = 32769;
    cfg.max_uri_handlers = 48;
    cfg.max_open_sockets = 6;
    cfg.lru_purge_enable = true;
    cfg.stack_size = 8192;
    cfg.core_id = 0;                                  // network side; the face renders on core 1
    cfg.task_priority = 5;
    cfg.uri_match_fn = NULL;
    esp_err_t e = httpd_start(&s_srv, &cfg);
    if (e != ESP_OK) return e;

    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_root},
        {.uri = "/index.html", .method = HTTP_GET, .handler = h_root},
        {.uri = "/setup", .method = HTTP_GET, .handler = h_root},
        {.uri = "/status", .method = HTTP_GET, .handler = h_status},
        {.uri = "/faces", .method = HTTP_GET, .handler = h_faces},
        {.uri = "/face", .method = HTTP_GET, .handler = h_face},
        {.uri = "/face", .method = HTTP_POST, .handler = h_face},
        {.uri = "/face", .method = HTTP_OPTIONS, .handler = h_options},
        {.uri = "/scan", .method = HTTP_GET, .handler = h_scan},
        {.uri = "/wifi", .method = HTTP_POST, .handler = h_wifi},
        {.uri = "/setup", .method = HTTP_POST, .handler = h_setup},
        {.uri = "/screen", .method = HTTP_GET, .handler = h_screen},
        {.uri = "/screen", .method = HTTP_POST, .handler = h_screen},
        {.uri = "/screen", .method = HTTP_OPTIONS, .handler = h_options},
        {.uri = "/screen/config", .method = HTTP_GET, .handler = h_screen_cfg_get},
        {.uri = "/screen/config", .method = HTTP_POST, .handler = h_screen_cfg_post},
        {.uri = "/music", .method = HTTP_GET, .handler = h_music},
        {.uri = "/music", .method = HTTP_POST, .handler = h_music},
        {.uri = "/music", .method = HTTP_OPTIONS, .handler = h_options},
        {.uri = "/music/config", .method = HTTP_GET, .handler = h_music_cfg_get},
        {.uri = "/music/config", .method = HTTP_POST, .handler = h_music_cfg_post},
        {.uri = "/music/art", .method = HTTP_GET, .handler = h_music_art},
        {.uri = "/calendar", .method = HTTP_GET, .handler = h_calendar_get},
        {.uri = "/calendar", .method = HTTP_POST, .handler = h_calendar_post},
        {.uri = "/photos", .method = HTTP_GET, .handler = h_photos_list},
        {.uri = "/photos", .method = HTTP_POST, .handler = h_photos_upload},
        {.uri = "/photos/delete", .method = HTTP_POST, .handler = h_photos_delete},
        {.uri = "/photos/show", .method = HTTP_POST, .handler = h_photos_show},
        {.uri = "/photo", .method = HTTP_GET, .handler = h_photo_get},
        // captive-portal probes (Android, iOS/macOS, Windows, Firefox, ...)
        {.uri = "/generate_204", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/gen_204", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/hotspot-detect.html", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/library/test/success.html", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/connecttest.txt", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/ncsi.txt", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/redirect", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/canonical.html", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/success.txt", .method = HTTP_GET, .handler = h_probe},
        {.uri = "/fwlink", .method = HTTP_GET, .handler = h_probe},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) httpd_register_uri_handler(s_srv, &uris[i]);
    httpd_register_err_handler(s_srv, HTTPD_404_NOT_FOUND, h_404);
    ESP_LOGI(TAG, "web server on :80 -- dashboard http://%s.local/ , API /status /face?e=<name>", CONFIG_ORVO_HOSTNAME);
    return ESP_OK;
}
