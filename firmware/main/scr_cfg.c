// scr_cfg.c -- screen settings: JSON <-> config, NVS load / save, applying voice + privacy settings.
#include "screen_app_priv.h"

static const char *TAG = "screen";
               // first-run setup finished (NVS orvo_scr/setup)
static bool s_listen_migrated;  // v1.5.10: NVS listen_wait has been moved to Off once

/* ------------------------------------------------------------------ settings */
static void rules_to_json(cJSON *arr, const sui_cfg_t *c)
{
    for (int i = 0; i < c->n_rules; i++) {
        const sui_rule_t *r = &c->rules[i];
        cJSON *o = cJSON_CreateObject();
        char t[8];
        cJSON_AddBoolToObject(o, "on", r->on);
        cJSON_AddNumberToObject(o, "days", r->days);
        snprintf(t, sizeof(t), "%02d:%02d", r->start_min / 60, r->start_min % 60);
        cJSON_AddStringToObject(o, "start", t);
        snprintf(t, sizeof(t), "%02d:%02d", r->end_min / 60, r->end_min % 60);
        cJSON_AddStringToObject(o, "end", t);
        cJSON_AddStringToObject(o, "mode", sui_mode_name((sui_mode_t)r->mode));
        cJSON_AddItemToArray(arr, o);
    }
}

static cJSON *cfg_to_json(const app_cfg_t *a)
{
    const sui_cfg_t *c = &a->ui;
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "idle_photos", c->idle_photos);
    cJSON_AddNumberToObject(j, "idle_s", c->idle_s);
    cJSON_AddNumberToObject(j, "photo_s", c->photo_s);
    cJSON_AddBoolToObject(j, "shuffle", c->shuffle);
    cJSON_AddStringToObject(j, "transition", c->kenburns ? "kenburns" : "crossfade");
    cJSON_AddBoolToObject(j, "kenburns", c->kenburns);
    cJSON_AddBoolToObject(j, "photo_clock", c->photo_clock);
    cJSON_AddNumberToObject(j, "cal_timeout_s", c->cal_timeout_s);
    cJSON_AddNumberToObject(j, "cal_days", c->cal_days);
    cJSON_AddBoolToObject(j, "h24", c->h24);
    cJSON_AddBoolToObject(j, "sounds", c->sounds);
    cJSON_AddBoolToObject(j, "voice_local", c->voice_local);
    cJSON_AddBoolToObject(j, "schedule_on", c->schedule_on);
    cJSON_AddNumberToObject(j, "brightness", c->brightness);
    cJSON_AddBoolToObject(j, "music_auto", c->music_auto);
    cJSON_AddNumberToObject(j, "music_linger_s", c->music_linger_s);
    cJSON_AddStringToObject(j, "tz", a->tz);
    cJSON_AddStringToObject(j, "tz_name", c->tz);
    cJSON_AddNumberToObject(j, "volume", c->volume);
    cJSON_AddBoolToObject(j, "wake_word", c->wake_on);
    cJSON_AddBoolToObject(j, "mic_off", c->mic_off);
    cJSON_AddBoolToObject(j, "privacy", c->privacy);
    cJSON_AddStringToObject(j, "language", sui_lang_get(c->lang) ? sui_lang_get(c->lang)->code : "en");
    cJSON_AddStringToObject(j, "ramble", sui_ramble_name(c->ramble));
    cJSON_AddBoolToObject(j, "ramble_quiet", c->ramble_quiet);
    cJSON_AddBoolToObject(j, "quiet", c->quiet);
    cJSON_AddStringToObject(j, "listen_wait", sui_listen_name(c->listen_wait));
    if (s_listen_migrated) cJSON_AddBoolToObject(j, "listen_migrated", true);
    char q[8];
    snprintf(q, sizeof(q), "%02d:%02d", c->quiet_start_min / 60, c->quiet_start_min % 60);
    cJSON_AddStringToObject(j, "quiet_start", q);
    snprintf(q, sizeof(q), "%02d:%02d", c->quiet_end_min / 60, c->quiet_end_min % 60);
    cJSON_AddStringToObject(j, "quiet_end", q);
    cJSON_AddBoolToObject(j, "touch_flip", a->touch_flip);
    cJSON_AddStringToObject(j, "cal_select", a->cal_select);
    rules_to_json(cJSON_AddArrayToObject(j, "rules"), c);
    return j;
}

static int parse_hhmm(const char *s)
{
    int h = 0, m = 0;
    if (!s || sscanf(s, "%d:%d", &h, &m) < 1 || h < 0 || h > 24 || m < 0 || m > 59) return -1;
    int v = h * 60 + m;
    return v > 1440 ? -1 : (v == 1440 ? 0 : v);
}

static bool jbool(cJSON *j, const char *k, bool *out)
{
    cJSON *v = cJSON_GetObjectItem(j, k);
    if (cJSON_IsBool(v)) { *out = cJSON_IsTrue(v); return true; }
    if (cJSON_IsNumber(v)) { *out = v->valuedouble != 0; return true; }
    return false;
}

static bool jnum(cJSON *j, const char *k, double lo, double hi, double *out)
{
    cJSON *v = cJSON_GetObjectItem(j, k);
    if (!cJSON_IsNumber(v)) return false;
    double d = v->valuedouble;
    *out = d < lo ? lo : (d > hi ? hi : d);
    return true;
}

// apply a (partial) JSON object onto *a; returns false + err on a bad schedule
static bool cfg_apply_json(app_cfg_t *a, cJSON *j, char *err, size_t en)
{
    sui_cfg_t *c = &a->ui;
    double d;
    jbool(j, "idle_photos", &c->idle_photos);
    if (jnum(j, "idle_s", 15, 7200, &d)) c->idle_s = (uint16_t)d;
    if (jnum(j, "photo_s", 3, 3600, &d)) c->photo_s = (uint16_t)d;
    jbool(j, "shuffle", &c->shuffle);
    jbool(j, "kenburns", &c->kenburns);
    cJSON *tr = cJSON_GetObjectItem(j, "transition");
    if (cJSON_IsString(tr)) c->kenburns = !strcasecmp(tr->valuestring, "kenburns");
    jbool(j, "photo_clock", &c->photo_clock);
    if (jnum(j, "cal_timeout_s", 0, 7200, &d)) c->cal_timeout_s = (uint16_t)d;
    if (jnum(j, "cal_days", 0, 7, &d)) c->cal_days = (uint16_t)d;
    jbool(j, "h24", &c->h24);
    jbool(j, "sounds", &c->sounds);
    jbool(j, "voice_local", &c->voice_local);
    jbool(j, "schedule_on", &c->schedule_on);
    if (jnum(j, "brightness", 5, 100, &d)) c->brightness = (uint8_t)d;
    jbool(j, "music_auto", &c->music_auto);
    if (jnum(j, "music_linger_s", 10, 3600, &d)) c->music_linger_s = (uint16_t)d;
    if (jnum(j, "volume", 0, 100, &d)) c->volume = (uint8_t)d;
    jbool(j, "wake_word", &c->wake_on);
    jbool(j, "mic_off", &c->mic_off);
    jbool(j, "privacy", &c->privacy);
    cJSON *lang = cJSON_GetObjectItem(j, "language");
    if (cJSON_IsString(lang))
        for (int i = 0; i < sui_lang_count(); i++) if (!strcasecmp(sui_lang_get(i)->code, lang->valuestring)) c->lang = (uint8_t)i;
    // time zone: "tz_name" = a zone Orvo knows ("America/Chicago"), "tz" = any POSIX TZ rule
    cJSON *tz = cJSON_GetObjectItem(j, "tz");
    cJSON *tzn = cJSON_GetObjectItem(j, "tz_name");
    if (cJSON_IsString(tz)) {
        snprintf(a->tz, sizeof(a->tz), "%s", tz->valuestring[0] ? tz->valuestring : DEFAULT_TZ);
        c->tz[0] = 0;
        for (int i = 0; i < sui_tz_count(); i++)
            if (!strcmp(sui_tz_get(i)->posix, a->tz)) { snprintf(c->tz, sizeof(c->tz), "%s", sui_tz_get(i)->id); break; }
    }
    if (cJSON_IsString(tzn)) {
        int z = sui_tz_find(tzn->valuestring);
        if (z < 0) { snprintf(err, en, "unknown tz_name (try America/Chicago)"); return false; }
        snprintf(c->tz, sizeof(c->tz), "%s", sui_tz_get(z)->id);
        snprintf(a->tz, sizeof(a->tz), "%s", sui_tz_get(z)->posix);
    }
    cJSON *rb = cJSON_GetObjectItem(j, "ramble");
    if (cJSON_IsString(rb) && !sui_ramble_parse(rb->valuestring, &c->ramble)) { snprintf(err, en, "ramble: off, rarely, sometimes or often"); return false; }
    if (cJSON_IsNumber(rb)) c->ramble = (uint8_t)(rb->valueint < 0 ? 0 : (rb->valueint >= SUI_RAMBLE_COUNT ? SUI_RAMBLE_COUNT - 1 : rb->valueint));
    if (cJSON_IsBool(rb)) c->ramble = cJSON_IsTrue(rb) ? SUI_RAMBLE_SOMETIMES : SUI_RAMBLE_OFF;
    jbool(j, "ramble_quiet", &c->ramble_quiet);
    jbool(j, "quiet", &c->quiet);
    cJSON *lw = cJSON_GetObjectItem(j, "listen_wait");
    if (cJSON_IsString(lw) && !sui_listen_parse(lw->valuestring, &c->listen_wait)) { snprintf(err, en, "listen_wait: off, short, normal or patient"); return false; }
    if (cJSON_IsNumber(lw)) c->listen_wait = (uint8_t)(lw->valueint < 0 ? 0 : (lw->valueint >= SUI_LISTEN_COUNT ? SUI_LISTEN_OFF : lw->valueint));
    int qs = parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItem(j, "quiet_start")));
    int qe = parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItem(j, "quiet_end")));
    if (qs >= 0) c->quiet_start_min = (uint16_t)qs;
    if (qe >= 0) c->quiet_end_min = (uint16_t)qe;
    jbool(j, "touch_flip", &a->touch_flip);
    cJSON *cs = cJSON_GetObjectItem(j, "cal_select");
    if (cJSON_IsString(cs)) snprintf(a->cal_select, sizeof(a->cal_select), "%s", cs->valuestring);
    else if (cJSON_IsArray(cs)) {
        a->cal_select[0] = 0;
        cJSON *it;
        cJSON_ArrayForEach(it, cs) if (cJSON_IsString(it)) {
            size_t l = strlen(a->cal_select);
            snprintf(a->cal_select + l, sizeof(a->cal_select) - l, "%s%s", l ? "," : "", it->valuestring);
        }
    }
    cJSON *rules = cJSON_GetObjectItem(j, "rules");
    if (cJSON_IsArray(rules)) {
        sui_rule_t nr[SUI_MAX_RULES];
        int n = 0;
        cJSON *it;
        cJSON_ArrayForEach(it, rules) {
            if (n >= SUI_MAX_RULES) { snprintf(err, en, "at most %d schedule rules", SUI_MAX_RULES); return false; }
            sui_rule_t r = {.on = true, .days = 0x7F};
            bool b;
            if (jbool(it, "on", &b)) r.on = b;
            cJSON *days = cJSON_GetObjectItem(it, "days");
            if (cJSON_IsNumber(days)) r.days = (uint8_t)((int)days->valuedouble & 0x7F);
            else if (cJSON_IsArray(days)) {
                r.days = 0;
                cJSON *dd;
                cJSON_ArrayForEach(dd, days) if (cJSON_IsNumber(dd) && dd->valueint >= 0 && dd->valueint < 7) r.days |= 1u << dd->valueint;
            }
            int st = parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItem(it, "start")));
            int en2 = parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItem(it, "end")));
            sui_mode_t m;
            if (st < 0 || en2 < 0) { snprintf(err, en, "rule %d: times must look like 07:30", n + 1); return false; }
            if (!sui_mode_parse(cJSON_GetStringValue(cJSON_GetObjectItem(it, "mode")), &m) || m == SUI_MODE_SETTINGS) {
                snprintf(err, en, "rule %d: mode must be face, photos, calendar or music", n + 1);
                return false;
            }
            r.start_min = (uint16_t)st;
            r.end_min = (uint16_t)en2;
            r.mode = (uint8_t)m;
            nr[n++] = r;
        }
        memcpy(c->rules, nr, sizeof(nr[0]) * n);
        c->n_rules = n;
    }
    return true;
}

void scr_cfg_load(void)
{
    sui_cfg_defaults(&s_cfg.ui);
    snprintf(s_cfg.tz, sizeof(s_cfg.tz), "%s", DEFAULT_TZ);
    s_cfg.touch_flip = false;
    s_cfg.cal_select[0] = 0;
    s_listen_migrated = true;          // default (no NVS) is already Off
    nvs_handle_t h;
    if (nvs_open("orvo_scr", NVS_READONLY, &h) != ESP_OK) return;
    size_t n = 0;
    bool need_save = false;
    if (nvs_get_str(h, "cfg", NULL, &n) == ESP_OK && n > 1 && n < 8192) {
        char *s = malloc(n);
        if (s && nvs_get_str(h, "cfg", s, &n) == ESP_OK) {
            cJSON *j = cJSON_Parse(s);
            char err[64];
            if (j && !cfg_apply_json(&s_cfg, j, err, sizeof(err))) ESP_LOGW(TAG, "saved settings: %s", err);
            // v1.5.9 saved short/normal/patient (default normal). Once, move it to Off
            // so this board gets v1.5.8 timing back; later choices are then kept.
            if (j && !cJSON_IsTrue(cJSON_GetObjectItem(j, "listen_migrated"))) {
                s_cfg.ui.listen_wait = SUI_LISTEN_OFF;
                need_save = true;
            }
            cJSON_Delete(j);
        }
        free(s);
    }
    nvs_close(h);
    if (need_save) {
        ESP_LOGI(TAG, "time to speak: moved saved value to off");
        scr_cfg_save();
    }
}

void scr_cfg_save(void)
{
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    cJSON *j = cfg_to_json(&s_cfg);
    xSemaphoreGive(s_cfg_mu);
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    nvs_handle_t h;
    if (s && nvs_open("orvo_scr", NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_set_str(h, "cfg", s) == ESP_OK) nvs_commit(h);
        nvs_close(h);
    }
    free(s);
}
// Settings that live outside the screen: speaker volume, microphone, wake word
void scr_apply_voice(const sui_cfg_t *c)
{
    audio_set_volume(c->volume);
    orvo_sat_set_mic(!(c->mic_off || c->privacy));
    orvo_sat_set_wake(c->wake_on);
    orvo_sat_set_listen_wait((orvo_listen_wait_t)(c->listen_wait < SUI_LISTEN_COUNT ? c->listen_wait : SUI_LISTEN_OFF));
    audio_set_quiet(c->quiet);
}

bool screen_app_privacy(void) { return s_cfg.ui.privacy; }

// render task: something changed on the Settings screen -> take it, apply it, save it
void scr_cfg_from_screen(void)
{
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    uint8_t old_b = s_cfg.ui.brightness;
    s_cfg.ui = s_mgr.cfg;
    int z = sui_tz_find(s_cfg.ui.tz);
    if (z >= 0) snprintf(s_cfg.tz, sizeof(s_cfg.tz), "%s", sui_tz_get(z)->posix);
    char tz[64];
    snprintf(tz, sizeof(tz), "%s", s_cfg.tz);
    sui_cfg_t ui = s_cfg.ui;
    xSemaphoreGive(s_cfg_mu);
    scr_apply_tz(tz);
    scr_apply_voice(&ui);
    if (ui.brightness != old_b) scr_work(WORK_BRIGHTNESS, ui.brightness);
    scr_work(WORK_SAVE, 0);
}

char *screen_app_config_json(void)
{
    if (!s_cfg_mu) return strdup("{}");
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    cJSON *j = cfg_to_json(&s_cfg);
    xSemaphoreGive(s_cfg_mu);
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

esp_err_t screen_app_config_set(const char *json, char *err, size_t en)
{
    if (!s_ready) { snprintf(err, en, "screen not ready"); return ESP_ERR_INVALID_STATE; }
    cJSON *j = cJSON_Parse(json);
    if (!j || !cJSON_IsObject(j)) { cJSON_Delete(j); snprintf(err, en, "send a JSON object"); return ESP_ERR_INVALID_ARG; }
    xSemaphoreTake(s_cfg_mu, portMAX_DELAY);
    app_cfg_t next = s_cfg;
    bool ok = cfg_apply_json(&next, j, err, en);
    bool bright = ok && next.ui.brightness != s_cfg.ui.brightness;
    bool sel = ok && strcmp(next.cal_select, s_cfg.cal_select) != 0;
    if (ok) { s_cfg = next; s_cfg_dirty = true; }
    char csv[sizeof(s_cfg.cal_select)];
    snprintf(csv, sizeof(csv), "%s", s_cfg.cal_select);
    int b = s_cfg.ui.brightness;
    xSemaphoreGive(s_cfg_mu);
    cJSON_Delete(j);
    if (!ok) return ESP_ERR_INVALID_ARG;
    if (sel) {
        xSemaphoreTake(s_cal_mu, portMAX_DELAY);
        sui_calendar_select(s_cal, csv);
        s_cal_version++;
        xSemaphoreGive(s_cal_mu);
    }
    if (bright) scr_work(WORK_BRIGHTNESS, b);
    scr_work(WORK_SAVE, 0);
    snprintf(err, en, "saved");
    return ESP_OK;
}
