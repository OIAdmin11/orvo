// portal_screen.c -- web API for the screen modes: screen / music / calendar / weather / photos endpoints.
#include "portal_priv.h"

static const char *TAG = "portal";

esp_err_t portal_h_screen(httpd_req_t *req)
{
    char mode[24] = {0}, action[24] = {0}, pin[8] = {0}, fors[24] = {0}, src[16] = {0};
    char *q = portal_get_query(req);
    char *body = NULL;
    if (req->method == HTTP_POST && req->content_len && req->content_len < 512) body = portal_read_body_alloc(req, 511);
    const char *srcs[2] = {q, body && body[0] != '{' ? body : NULL};
    for (int i = 0; i < 2; i++) {
        if (!srcs[i]) continue;
        if (!mode[0]) portal_form_get(srcs[i], "mode", mode, sizeof(mode));
        if (!action[0]) portal_form_get(srcs[i], "action", action, sizeof(action));
        if (!pin[0]) portal_form_get(srcs[i], "pin", pin, sizeof(pin));
        if (!fors[0]) portal_form_get(srcs[i], "for", fors, sizeof(fors));
        if (!src[0]) portal_form_get(srcs[i], "src", src, sizeof(src));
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
    if (!mode[0] && !action[0] && !pin[0]) return portal_send_text_json(req, screen_app_status_json(), NULL);
    int pv = !pin[0] ? -1 : (pin[0] == '1' || pin[0] == 't' || pin[0] == 'y' ? 1 : 0);
    char msg[96];
    esp_err_t e = screen_app_command(mode[0] ? mode : NULL, action[0] ? action : NULL, pv, fors[0] ? strtof(fors, NULL) : 0.f,
                                     src[0] ? src : "remote", msg, sizeof(msg));
    return portal_reply(req, e == ESP_OK, msg);
}

esp_err_t portal_h_screen_cfg_post(httpd_req_t *req)
{
    char *b = portal_read_body_alloc(req, 8192);
    if (!b) return portal_reply(req, false, "send the settings as JSON (max 8 KB)");
    char err[96];
    esp_err_t e = screen_app_config_set(b, err, sizeof(err));
    free(b);
    if (e != ESP_OK) return portal_reply(req, false, err);
    return portal_send_text_json(req, screen_app_config_json(), NULL);
}

/* ---------------------------------------------------------------- music */
// GET /music -> status;  GET /music?cmd=next  or  POST /music  cmd=volume&arg=40 | {"cmd":"seek","arg":-30}
esp_err_t portal_h_music(httpd_req_t *req)
{
    char cmd[24] = {0}, arg[16] = {0};
    char *q = portal_get_query(req);
    char *body = NULL;
    if (req->method == HTTP_POST && req->content_len && req->content_len < 256) body = portal_read_body_alloc(req, 255);
    const char *srcs[2] = {q, body && body[0] != '{' ? body : NULL};
    for (int i = 0; i < 2; i++) {
        if (!srcs[i]) continue;
        if (!cmd[0]) portal_form_get(srcs[i], "cmd", cmd, sizeof(cmd));
        if (!arg[0]) portal_form_get(srcs[i], "arg", arg, sizeof(arg));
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
    if (!cmd[0]) return portal_send_text_json(req, music_app_status_json(), NULL);
    char msg[96];
    esp_err_t e = music_app_command(cmd, arg[0] ? atoi(arg) : 0, msg, sizeof(msg));
    return portal_reply(req, e == ESP_OK, msg);
}

esp_err_t portal_h_music_cfg_post(httpd_req_t *req)
{
    char *b = portal_read_body_alloc(req, 1024);
    if (!b) return portal_reply(req, false, "send the settings as JSON");
    char err[96];
    esp_err_t e = music_app_config_set(b, err, sizeof(err));
    free(b);
    if (e != ESP_OK) return portal_reply(req, false, err);
    return portal_send_text_json(req, music_app_config_json(), NULL);
}

// GET /music/art -> the current cover (JPEG), 404 when there is none
esp_err_t portal_h_music_art(httpd_req_t *req)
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

esp_err_t portal_h_calendar_post(httpd_req_t *req)
{
    char *b = portal_read_body_alloc(req, 96 * 1024);
    if (!b) return portal_reply(req, false, "calendar JSON missing or too big (max 96 KB)");
    char msg[96];
    esp_err_t e = screen_app_calendar_push(b, msg, sizeof(msg));
    free(b);
    return portal_reply(req, e == ESP_OK, msg);
}

esp_err_t portal_h_weather(httpd_req_t *req)
{
    if (req->method == HTTP_GET) return portal_send_text_json(req, screen_app_weather_json(), NULL);
    char *b = portal_read_body_alloc(req, 16 * 1024);
    if (!b) return portal_reply(req, false, "weather JSON missing or too big (max 16 KB)");
    char msg[96];
    esp_err_t e = screen_app_weather_push(b, msg, sizeof(msg));
    free(b);
    return portal_reply(req, e == ESP_OK, msg);
}

esp_err_t portal_h_photos_list(httpd_req_t *req)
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
    return portal_send_json(req, j, NULL);
}

esp_err_t portal_h_photos_upload(httpd_req_t *req)
{
    char name[64] = "photo";
    char *q = portal_get_query(req);
    portal_form_get(q, "name", name, sizeof(name));
    free(q);
    if (req->content_len < 64 || req->content_len > 6 * 1024 * 1024) return portal_reply(req, false, "send one JPEG photo (up to 6 MB)");
    char final[64];
    FILE *f = photos_create(name, final, sizeof(final));
    if (!f) return portal_reply(req, false, strcmp(photos_storage(), "none") ? "Orvo's photo space is full" : "no photo storage (insert a microSD card)");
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
    if (e != ESP_OK) return portal_reply(req, false, got == 0 ? "that isn't a JPEG photo" : "upload failed (is the photo space full?)");
    screen_app_photos_changed();
    ESP_LOGI(TAG, "photo saved: %s (%u bytes)", final, (unsigned)got);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    cJSON_AddStringToObject(j, "name", final);
    cJSON_AddNumberToObject(j, "count", photos_count());
    return portal_send_json(req, j, NULL);
}

esp_err_t portal_h_photos_delete(httpd_req_t *req)
{
    char name[64] = {0};
    char *q = portal_get_query(req);
    portal_form_get(q, "name", name, sizeof(name));
    free(q);
    esp_err_t e = !strcmp(name, "*") ? photos_delete_all() : photos_delete(name);
    if (e == ESP_OK) screen_app_photos_changed();
    return portal_reply(req, e == ESP_OK, e == ESP_OK ? "deleted" : "no such photo");
}

esp_err_t portal_h_photo_get(httpd_req_t *req)
{
    char name[64] = {0}, path[112];
    char *q = portal_get_query(req);
    portal_form_get(q, "name", name, sizeof(name));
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

esp_err_t portal_h_photos_show(httpd_req_t *req)
{
    char name[64] = {0};
    char *q = portal_get_query(req);
    portal_form_get(q, "name", name, sizeof(name));
    free(q);
    esp_err_t e = screen_app_show_photo(name);
    return portal_reply(req, e == ESP_OK, e == ESP_OK ? "showing it" : "no such photo");
}
