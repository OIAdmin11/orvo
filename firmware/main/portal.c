// portal.c -- Orvo's little web server (port 80) on the home network. Wi-Fi itself is set up on
// Orvo's touch screen (Settings > Wi-Fi); there is no setup hotspot or captive portal.
//
//   GET  /                 dashboard (portal.html, gzip, one self-contained page; ?tour = the tour)
//   GET  /status           JSON: wifi, ip, Home Assistant connection, current face, fw version
//   GET|POST /face?e=<name>[&hold=<s>]   show a face (hold default 8 s, 0 = until next command)
//   GET  /faces            JSON list of accepted face names
//   GET  /screen           JSON: screen mode status (mode, override, schedule, photos, calendar)
//   GET|POST /screen?mode=face|photos|calendar|music|settings|normal[&pin=1][&for=<s>][&src=voice]
//            /screen?action=next|prev|pause|resume|toggle_pause|pin|unpin|clear
//   GET|POST /screen/config  JSON settings (slideshow, calendar, schedule rules, time zone, ...)
//   GET|POST /calendar       events pushed by the hub ({now, calendars:[], events:[]}) / read back
//   GET  /photos             JSON list;  POST /photos?name=<file>  raw JPEG body (<= 6 MB)
//   POST /photos/delete?name=<file> (name=* = all);  GET /photo?name=<file>;  POST /photos/show?name=
//
// All face changes are queued to the render task (core 1) through app_face_request().
// (split: web server core: start-up, request helpers, page, status and face API.)
#include "portal_priv.h"

static const char *TAG = "portal";
// main/portal.html, gzip -9 at build time (see main/CMakeLists.txt)
extern const uint8_t portal_gz_start[] asm("_binary_portal_html_gz_start");
extern const uint8_t portal_gz_end[] asm("_binary_portal_html_gz_end");

static httpd_handle_t s_srv;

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
bool portal_form_get(const char *qs, const char *key, char *out, size_t n)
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

char *portal_get_query(httpd_req_t *req)
{
    size_t n = httpd_req_get_url_query_len(req);
    if (!n) return NULL;
    char *q = malloc(n + 1);
    if (q && httpd_req_get_url_query_str(req, q, n + 1) != ESP_OK) { free(q); q = NULL; }
    return q;
}

esp_err_t portal_send_json(httpd_req_t *req, cJSON *j, const char *status)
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

/* ---------------------------------------------------------------- handlers */
static esp_err_t h_root(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");   // every browser accepts gzip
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
    cJSON_AddItemToObject(j, "diag", diag_json());      // last restart reason, RAM, stack left per task
    return portal_send_json(req, j, NULL);
}

static esp_err_t h_faces(httpd_req_t *req)
{
    cJSON *j = cJSON_CreateObject();
    cJSON *a = cJSON_AddArrayToObject(j, "faces");
    for (int i = 0; i < EXPR_COUNT; i++)
        cJSON_AddItemToArray(a, cJSON_CreateString(i == EXPR_DRINKING ? "drink" : face_expr_name((face_expr_t)i)));
    cJSON_AddItemToArray(a, cJSON_CreateString("idle"));
    cJSON_AddStringToObject(j, "current", face_expr_name(app_face_current()));
    return portal_send_json(req, j, NULL);
}

static esp_err_t h_face(httpd_req_t *req)
{
    char name[32] = {0}, hold_s[16] = {0};
    char *q = portal_get_query(req);
    bool have = portal_form_get(q, "e", name, sizeof(name)) || portal_form_get(q, "expression", name, sizeof(name)) ||
                portal_form_get(q, "name", name, sizeof(name));
    portal_form_get(q, "hold", hold_s, sizeof(hold_s));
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
                have = portal_form_get(body, "e", name, sizeof(name)) || portal_form_get(body, "expression", name, sizeof(name));
                portal_form_get(body, "hold", hold_s, sizeof(hold_s));
            }
        }
    }
    face_expr_t e;
    cJSON *j = cJSON_CreateObject();
    if (!have || !app_face_parse(name, &e)) {
        cJSON_AddBoolToObject(j, "ok", false);
        cJSON_AddStringToObject(j, "error", have ? "unknown face" : "missing ?e=<face>");
        cJSON_AddStringToObject(j, "faces", app_face_names());
        return portal_send_json(req, j, "400 Bad Request");
    }
    float hold = hold_s[0] ? strtof(hold_s, NULL) : -1.f;
    if (hold_s[0] && hold < 0.f) hold = -1.f;
    bool ok = app_face_request(e, hold, "web /face");
    cJSON_AddBoolToObject(j, "ok", ok);
    cJSON_AddStringToObject(j, "face", e >= EXPR_COUNT ? "idle" : face_expr_name(e));
    cJSON_AddNumberToObject(j, "hold", e >= EXPR_COUNT ? 0 : (hold < 0.f ? 8 : (hold > 3600.f ? 3600 : hold)));
    return portal_send_json(req, j, ok ? NULL : "503 Service Unavailable");
}

static esp_err_t h_404(httpd_req_t *req, httpd_err_code_t err)
{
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
esp_err_t portal_send_text_json(httpd_req_t *req, char *txt, const char *status)
{
    if (status) httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_sendstr(req, txt ? txt : "{}");
    free(txt);
    return e;
}

esp_err_t portal_reply(httpd_req_t *req, bool ok, const char *msg)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    cJSON_AddStringToObject(j, ok ? "message" : "error", msg ? msg : "");
    return portal_send_json(req, j, ok ? NULL : "400 Bad Request");
}

// read a whole (JSON) body up to max bytes into a malloc'd string
char *portal_read_body_alloc(httpd_req_t *req, size_t max)
{
    if (req->content_len == 0 || req->content_len > max) return NULL;
    char *b = malloc(req->content_len + 1);
    if (b && read_body(req, b, req->content_len + 1) < 0) { free(b); b = NULL; }
    return b;
}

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
        {.uri = "/status", .method = HTTP_GET, .handler = h_status},
        {.uri = "/faces", .method = HTTP_GET, .handler = h_faces},
        {.uri = "/face", .method = HTTP_GET, .handler = h_face},
        {.uri = "/face", .method = HTTP_POST, .handler = h_face},
        {.uri = "/face", .method = HTTP_OPTIONS, .handler = h_options},
        {.uri = "/screen", .method = HTTP_GET, .handler = portal_h_screen},
        {.uri = "/screen", .method = HTTP_POST, .handler = portal_h_screen},
        {.uri = "/screen", .method = HTTP_OPTIONS, .handler = h_options},
        {.uri = "/screen/config", .method = HTTP_GET, .handler = h_screen_cfg_get},
        {.uri = "/screen/config", .method = HTTP_POST, .handler = portal_h_screen_cfg_post},
        {.uri = "/music", .method = HTTP_GET, .handler = portal_h_music},
        {.uri = "/music", .method = HTTP_POST, .handler = portal_h_music},
        {.uri = "/music", .method = HTTP_OPTIONS, .handler = h_options},
        {.uri = "/music/config", .method = HTTP_GET, .handler = h_music_cfg_get},
        {.uri = "/music/config", .method = HTTP_POST, .handler = portal_h_music_cfg_post},
        {.uri = "/music/art", .method = HTTP_GET, .handler = portal_h_music_art},
        {.uri = "/calendar", .method = HTTP_GET, .handler = h_calendar_get},
        {.uri = "/calendar", .method = HTTP_POST, .handler = portal_h_calendar_post},
        {.uri = "/weather", .method = HTTP_GET, .handler = portal_h_weather},
        {.uri = "/weather", .method = HTTP_POST, .handler = portal_h_weather},
        {.uri = "/photos", .method = HTTP_GET, .handler = portal_h_photos_list},
        {.uri = "/photos", .method = HTTP_POST, .handler = portal_h_photos_upload},
        {.uri = "/photos/delete", .method = HTTP_POST, .handler = portal_h_photos_delete},
        {.uri = "/photos/show", .method = HTTP_POST, .handler = portal_h_photos_show},
        {.uri = "/photo", .method = HTTP_GET, .handler = portal_h_photo_get},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) httpd_register_uri_handler(s_srv, &uris[i]);
    httpd_register_err_handler(s_srv, HTTPD_404_NOT_FOUND, h_404);
    ESP_LOGI(TAG, "web server on :80 -- dashboard http://%s.local/ , API /status /face?e=<name>", CONFIG_ORVO_HOSTNAME);
    return ESP_OK;
}
