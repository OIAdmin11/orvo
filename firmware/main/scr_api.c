// scr_api.c -- the screen's HTTP / console API: mode commands, status JSON, calendar push, photo control.
#include "screen_app_priv.h"

static const char *TAG = "screen";

/* ------------------------------------------------------------------ thread-safe API */
static sui_src_t parse_src(const char *s)
{
    if (!s) return SUI_SRC_REMOTE;
    if (!strcasecmp(s, "touch")) return SUI_SRC_TOUCH;
    if (!strcasecmp(s, "voice")) return SUI_SRC_VOICE;
    if (!strcasecmp(s, "schedule")) return SUI_SRC_SCHEDULE;
    return SUI_SRC_REMOTE;
}

esp_err_t screen_app_command(const char *mode, const char *action, int pin, float for_s, const char *src,
                             char *msg, size_t msg_n)
{
    if (!s_ready) { snprintf(msg, msg_n, "screen not ready"); return ESP_ERR_INVALID_STATE; }
    sui_src_t sr = parse_src(src);
    if (mode && *mode) {
        sui_mode_t m;
        if (!strcasecmp(mode, "normal") || !strcasecmp(mode, "auto") || !strcasecmp(mode, "schedule")) {
            cmd_t c = {.kind = CMD_CLEAR, .src = sr};
            post_cmd(&c);
            snprintf(msg, msg_n, "back to normal");
            return ESP_OK;
        }
        if (!sui_mode_parse(mode, &m)) { snprintf(msg, msg_n, "mode must be face, photos, calendar, music or settings"); return ESP_ERR_INVALID_ARG; }
        sui_vc_t vc = m == SUI_MODE_FACE ? SUI_VC_FACE : (m == SUI_MODE_PHOTOS ? SUI_VC_PHOTOS :
                      (m == SUI_MODE_CALENDAR ? SUI_VC_CALENDAR : (m == SUI_MODE_MUSIC ? SUI_VC_MUSIC : SUI_VC_SETTINGS)));
        if (sr == SUI_SRC_VOICE && scr_voice_dupe(vc)) { snprintf(msg, msg_n, "already done"); return ESP_OK; }
        cmd_t c = {.kind = CMD_MODE, .mode = m, .src = sr, .arg = pin, .for_s = for_s};
        post_cmd(&c);
        snprintf(msg, msg_n, "%s", sui_mode_name(m));
        if (!action || !*action) return ESP_OK;
    } else if (pin >= 0 && (!action || !*action)) {
        cmd_t c = {.kind = CMD_PIN, .arg = pin, .src = sr};
        post_cmd(&c);
        snprintf(msg, msg_n, pin ? "pinned" : "unpinned");
        return ESP_OK;
    }
    if (!action || !*action) { snprintf(msg, msg_n, "give mode= or action="); return ESP_ERR_INVALID_ARG; }
    cmd_t c = {.src = sr};
    sui_vc_t vc = SUI_VC_NONE;
    if (!strcasecmp(action, "next")) { c.kind = CMD_SKIP; c.arg = 1; vc = SUI_VC_NEXT; }
    else if (!strcasecmp(action, "prev") || !strcasecmp(action, "previous")) { c.kind = CMD_SKIP; c.arg = -1; vc = SUI_VC_PREV; }
    else if (!strcasecmp(action, "pause")) { c.kind = CMD_PAUSE; c.arg = 1; vc = SUI_VC_PAUSE; }
    else if (!strcasecmp(action, "resume") || !strcasecmp(action, "play")) { c.kind = CMD_PAUSE; c.arg = 0; vc = SUI_VC_RESUME; }
    else if (!strcasecmp(action, "toggle_pause")) { c.kind = CMD_PAUSE; c.arg = 2; }
    else if (!strcasecmp(action, "pin")) { c.kind = CMD_PIN; c.arg = 1; }
    else if (!strcasecmp(action, "unpin")) { c.kind = CMD_PIN; c.arg = 0; }
    else if (!strcasecmp(action, "clear") || !strcasecmp(action, "normal")) { c.kind = CMD_CLEAR; }
    else if (!strcasecmp(action, "ramble") || !strcasecmp(action, "story")) { scr_ramble_now(); snprintf(msg, msg_n, "story time"); return ESP_OK; }
    else { snprintf(msg, msg_n, "unknown action (next, prev, pause, resume, toggle_pause, pin, unpin, clear, ramble)"); return ESP_ERR_INVALID_ARG; }
    if (sr == SUI_SRC_VOICE && vc != SUI_VC_NONE && scr_voice_dupe(vc)) { snprintf(msg, msg_n, "already done"); return ESP_OK; }
    post_cmd(&c);
    snprintf(msg, msg_n, "%s", action);
    return ESP_OK;
}

static const char *photo_storage_label(void)
{
    const char *s = photos_storage();
    return !strcmp(s, "sd") ? "microSD card" : (!strcmp(s, "flash") ? "Orvo's memory" : "none");
}

char *screen_app_status_json(void)
{
    snap_t n;
    portENTER_CRITICAL(&s_mux);
    n = s_snap;
    portEXIT_CRITICAL(&s_mux);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ready", s_ready);
    cJSON_AddBoolToObject(j, "setup_done", s_setup_done);
    cJSON_AddBoolToObject(j, "mic_off", s_cfg.ui.mic_off || s_cfg.ui.privacy);
    cJSON_AddBoolToObject(j, "quiet", s_cfg.ui.quiet);
    cJSON_AddBoolToObject(j, "privacy", s_cfg.ui.privacy);
    cJSON_AddStringToObject(j, "mode", sui_mode_name(n.shown));
    cJSON_AddStringToObject(j, "label", sui_mode_label(n.shown));
    cJSON_AddStringToObject(j, "target", sui_mode_name(n.desired));
    cJSON_AddBoolToObject(j, "pinned", n.pinned);
    cJSON_AddBoolToObject(j, "paused", n.paused);
    cJSON_AddBoolToObject(j, "menu", n.menu);
    cJSON_AddBoolToObject(j, "talking", n.conv);
    cJSON *o = cJSON_AddObjectToObject(j, "override");
    cJSON_AddBoolToObject(o, "active", n.ovr);
    if (n.ovr) {
        cJSON_AddStringToObject(o, "mode", sui_mode_name(n.ovr_mode));
        cJSON_AddStringToObject(o, "source", sui_src_name(n.ovr_src));
        if (n.ovr_left > 0) cJSON_AddNumberToObject(o, "seconds_left", (int)n.ovr_left);
    }
    cJSON_AddNumberToObject(j, "idle_s", (int)n.idle_s);
    cJSON *sc = cJSON_AddObjectToObject(j, "schedule");
    cJSON_AddBoolToObject(sc, "on", s_mgr.cfg.schedule_on);
    cJSON_AddNumberToObject(sc, "active_rule", n.rule);
    if (n.rule >= 0 && n.rule < s_mgr.cfg.n_rules) cJSON_AddStringToObject(sc, "mode", sui_mode_name((sui_mode_t)s_mgr.cfg.rules[n.rule].mode));
    cJSON_AddBoolToObject(sc, "clock_ok", n.time_valid);
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char tbuf[40];
    strftime(tbuf, sizeof(tbuf), "%a %Y-%m-%d %H:%M", &tm);
    cJSON_AddStringToObject(sc, "local_time", n.time_valid ? tbuf : "unknown");
    cJSON *p = cJSON_AddObjectToObject(j, "photos");
    cJSON_AddNumberToObject(p, "count", photos_count());
    char name[64];
    if (n.photo_idx >= 0 && photos_name(n.photo_idx, name, sizeof(name))) cJSON_AddStringToObject(p, "current", name);
    cJSON_AddStringToObject(p, "storage", photos_storage());
    cJSON_AddStringToObject(p, "storage_label", photo_storage_label());
    uint64_t tot, fr;
    photos_space(&tot, &fr);
    cJSON_AddNumberToObject(p, "total_bytes", (double)tot);
    cJSON_AddNumberToObject(p, "free_bytes", (double)fr);
    cJSON *ca = cJSON_AddObjectToObject(j, "calendar");
    xSemaphoreTake(s_cal_mu, portMAX_DELAY);
    cJSON_AddNumberToObject(ca, "updated", (double)s_cal->updated);
    cJSON_AddNumberToObject(ca, "events", s_cal->n_events);
    cJSON_AddNumberToObject(ca, "calendars", s_cal->n_cals);
    xSemaphoreGive(s_cal_mu);
    cJSON_AddBoolToObject(j, "touch", s_touch_ok);
    orvo_music_state_t ms;
    orvo_music_get(&ms);
    cJSON *mu = cJSON_AddObjectToObject(j, "music");
    cJSON_AddBoolToObject(mu, "connected", ms.connected);
    cJSON_AddBoolToObject(mu, "active", ms.active);
    cJSON_AddBoolToObject(mu, "playing", ms.playing);
    if (ms.active) {
        cJSON_AddStringToObject(mu, "title", ms.title);
        cJSON_AddStringToObject(mu, "artist", ms.artist);
    }
    scr_ramble_status(j);
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

esp_err_t screen_app_calendar_push(const char *json, char *msg, size_t mn)
{
    if (!s_ready) { snprintf(msg, mn, "screen not ready"); return ESP_ERR_INVALID_STATE; }
    static SemaphoreHandle_t stage_mu;
    if (!stage_mu) stage_mu = xSemaphoreCreateMutex();
    xSemaphoreTake(stage_mu, portMAX_DELAY);
    int64_t now_hint = 0;
    int n = sui_calendar_parse(s_cal_stage, json, &now_hint);
    if (n < 0) { xSemaphoreGive(stage_mu); snprintf(msg, mn, "bad calendar JSON"); return ESP_ERR_INVALID_ARG; }
    // the hub's clock as a fallback when NTP is unreachable
    if (!clock_valid() && now_hint > 1767225600) {
        struct timeval tv = {.tv_sec = (time_t)now_hint};
        settimeofday(&tv, NULL);
        ESP_LOGI(TAG, "clock set from the calendar push");
    }
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    char csv[sizeof(s_cfg.cal_select)];
    snprintf(csv, sizeof(csv), "%s", s_cfg.cal_select);
    xSemaphoreGive(s_cfg_mu);
    sui_calendar_select(s_cal_stage, csv);
    s_cal_stage->updated = time(NULL);
    xSemaphoreTake(s_cal_mu, portMAX_DELAY);
    memcpy(s_cal, s_cal_stage, sizeof(*s_cal));
    s_cal_version++;
    xSemaphoreGive(s_cal_mu);
    int cals = s_cal_stage->n_cals;
    xSemaphoreGive(stage_mu);
    snprintf(msg, mn, "%d events from %d calendars", n, cals);
    ESP_LOGI(TAG, "calendar: %s", msg);
    return ESP_OK;
}

char *screen_app_calendar_json(void)
{
    cJSON *j = cJSON_CreateObject();
    if (s_ready) {
        xSemaphoreTake(s_cal_mu, portMAX_DELAY);
        cJSON_AddNumberToObject(j, "updated", (double)s_cal->updated);
        cJSON *cals = cJSON_AddArrayToObject(j, "calendars");
        for (int i = 0; i < s_cal->n_cals; i++) {
            const sui_cal_src_t *c = &s_cal->cals[i];
            cJSON *o = cJSON_CreateObject();
            char col[8];
            snprintf(col, sizeof(col), "#%06lx", (unsigned long)(c->color & 0xFFFFFF));
            cJSON_AddStringToObject(o, "id", c->id);
            cJSON_AddStringToObject(o, "name", c->name[0] ? c->name : c->id);
            cJSON_AddStringToObject(o, "color", col);
            cJSON_AddBoolToObject(o, "selected", c->selected);
            int cnt = 0;
            for (int k = 0; k < s_cal->n_events; k++) cnt += s_cal->ev[k].cal == i;
            cJSON_AddNumberToObject(o, "events", cnt);
            cJSON_AddItemToArray(cals, o);
        }
        cJSON *evs = cJSON_AddArrayToObject(j, "events");
        for (int k = 0; k < s_cal->n_events; k++) {
            const sui_event_t *e = &s_cal->ev[k];
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "summary", e->title);
            cJSON_AddNumberToObject(o, "start", (double)e->start);
            cJSON_AddNumberToObject(o, "end", (double)e->end);
            cJSON_AddBoolToObject(o, "all_day", e->all_day);
            if (e->cal < s_cal->n_cals) cJSON_AddStringToObject(o, "cal", s_cal->cals[e->cal].id);
            if (e->where[0]) cJSON_AddStringToObject(o, "location", e->where);
            cJSON_AddItemToArray(evs, o);
        }
        xSemaphoreGive(s_cal_mu);
    }
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

void screen_app_photos_changed(void) { if (s_loader) xTaskNotifyGive(s_loader); }

esp_err_t screen_app_show_photo(const char *name)
{
    int i = photos_find(name);
    if (i < 0) return ESP_ERR_NOT_FOUND;
    cmd_t c = {.kind = CMD_SHOW_PHOTO, .arg = i, .src = SUI_SRC_REMOTE};
    post_cmd(&c);
    return ESP_OK;
}
