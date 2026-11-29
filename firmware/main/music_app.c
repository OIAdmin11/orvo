// music_app.c -- see music_app.h
#include "music_app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include "audio_p4.h"
#include "net.h"
#include "orvo_music.h"

static const char *TAG = "music_app";

static bool net_ready(void) { return net_has_ip(); }

esp_err_t music_app_start(void)
{
#if CONFIG_ORVO_MUSIC
    orvo_music_cfg_t c = {
        .name = CONFIG_ORVO_SAT_NAME,
        .version = esp_app_get_description()->version,
        .audio = {.spk_acquire = audio_music_acquire, .spk_release = audio_music_release, .spk_wanted = audio_music_wanted,
                  .spk_write = audio_music_write, .out_latency_ms = audio_out_latency_ms()},
        .net_ready = net_ready,
    };
    esp_err_t e = orvo_music_start(&c);
    if (e != ESP_OK) ESP_LOGE(TAG, "music player unavailable: %s", esp_err_to_name(e));
    return e;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

char *music_app_status_json(void)
{
    orvo_music_state_t s;
    orvo_music_get(&s);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "enabled", s.started);
    cJSON_AddBoolToObject(j, "connected", s.connected);
    cJSON_AddBoolToObject(j, "paired", s.paired);
    cJSON_AddBoolToObject(j, "active", s.active);
    cJSON_AddBoolToObject(j, "playing", s.playing);
    cJSON_AddBoolToObject(j, "streaming", s.streaming);
    cJSON_AddBoolToObject(j, "ducked", s.ducked);
    cJSON_AddStringToObject(j, "kind", s.book ? "audiobook" : "music");
    cJSON_AddStringToObject(j, "title", s.title);
    cJSON_AddStringToObject(j, "artist", s.artist);
    cJSON_AddStringToObject(j, "album", s.album);
    cJSON_AddNumberToObject(j, "position_s", s.pos_ms / 1000);
    cJSON_AddNumberToObject(j, "duration_s", s.dur_ms / 1000);
    cJSON_AddNumberToObject(j, "volume", s.volume);
    cJSON_AddBoolToObject(j, "muted", s.muted);
    cJSON_AddBoolToObject(j, "has_art", s.has_art);
    cJSON *c = cJSON_AddObjectToObject(j, "can");
    cJSON_AddBoolToObject(c, "pause", s.can_pause);
    cJSON_AddBoolToObject(c, "next", s.can_next);
    cJSON_AddBoolToObject(c, "previous", s.can_prev);
    cJSON_AddBoolToObject(c, "seek", s.can_seek);
    if (s.streaming) {
        cJSON_AddNumberToObject(j, "rate", s.rate);
        cJSON_AddNumberToObject(j, "channels", s.channels);
    }
    cJSON_AddNumberToObject(j, "underruns", s.underruns);
    cJSON_AddStringToObject(j, "player_id", orvo_music_client_id());
    char *out = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return out;
}

esp_err_t music_app_command(const char *cmd, int arg, char *msg, size_t n)
{
    orvo_music_cmd_t c;
    if (!orvo_music_cmd_parse(cmd, &c)) {
        snprintf(msg, n, "unknown command (play, pause, toggle, stop, next, prev, seek, volume, volume_step, mute)");
        return ESP_ERR_INVALID_ARG;
    }
    if (!orvo_music_command(c, arg)) {
        snprintf(msg, n, "my music isn't connected right now");
        return ESP_ERR_INVALID_STATE;
    }
    snprintf(msg, n, "%s", cmd);
    return ESP_OK;
}

char *music_app_config_json(void)
{
    orvo_music_settings_t s;
    orvo_music_get_settings(&s);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "on_voice", s.pause_for_voice ? "pause" : "mute");
    cJSON_AddBoolToObject(j, "guest_access", s.guest_access);
    cJSON_AddNumberToObject(j, "start_volume", s.start_volume);
    char tok[96];
    if (orvo_music_pairing_token(tok, sizeof(tok))) cJSON_AddStringToObject(j, "pairing_token", tok);
    char *out = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return out;
}

esp_err_t music_app_config_set(const char *json, char *err, size_t n)
{
    cJSON *j = cJSON_Parse(json);
    if (!j) { snprintf(err, n, "bad JSON"); return ESP_ERR_INVALID_ARG; }
    orvo_music_settings_t s;
    orvo_music_get_settings(&s);
    cJSON *v = cJSON_GetObjectItem(j, "on_voice");
    if (cJSON_IsString(v)) s.pause_for_voice = strcmp(v->valuestring, "mute") != 0;
    v = cJSON_GetObjectItem(j, "guest_access");
    if (cJSON_IsBool(v)) s.guest_access = cJSON_IsTrue(v);
    v = cJSON_GetObjectItem(j, "start_volume");
    if (cJSON_IsNumber(v)) s.start_volume = (uint8_t)(v->valueint < 0 ? 0 : (v->valueint > 100 ? 100 : v->valueint));
    cJSON_Delete(j);
    esp_err_t e = orvo_music_set_settings(&s);
    if (e != ESP_OK) snprintf(err, n, "couldn't save (%s)", esp_err_to_name(e));
    return e;
}
