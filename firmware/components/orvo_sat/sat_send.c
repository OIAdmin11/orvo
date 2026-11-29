// sat_send.c -- outgoing Wyoming events: info (describe), run-pipeline.
#include "sat_priv.h"

/* ------------------------------------------------------------------ sending */
// a write failed part-way: the stream can't be trusted any more, so drop the connection (call with wmu held)
static void send_failed(const char *type)
{
    sat_log("sending %s failed (%s) -- dropping the connection", type, strerror(errno));
    shutdown(g_sat.client_fd, SHUT_RDWR);
}

int sat_send_event(const char *type, cJSON *data, const void *payload, uint32_t plen)
{
    pthread_mutex_lock(&g_sat.wmu);
    int rc = -1;
    if (g_sat.client_fd >= 0) {
        rc = wy_write_event(g_sat.client_fd, type, data, payload, plen);
        if (rc) send_failed(type);   // server thread will notice and clean up
    }
    pthread_mutex_unlock(&g_sat.wmu);
    cJSON_Delete(data);
    return rc;
}

int sat_send_raw(const char *type, const char *data_json, const void *payload, uint32_t plen)
{
    pthread_mutex_lock(&g_sat.wmu);
    int rc = -1;
    if (g_sat.client_fd >= 0) {
        rc = wy_write_event_raw(g_sat.client_fd, type, data_json, payload, plen);
        if (rc) send_failed(type);
    }
    pthread_mutex_unlock(&g_sat.wmu);
    return rc;
}

// the "info" answer to describe (sent on the satellite connection or on a side connection)
cJSON *sat_info_json(void)
{
    cJSON *d = cJSON_CreateObject();
    const char *empty[] = {"asr", "tts", "handle", "intent", "wake"};
    for (unsigned i = 0; i < sizeof(empty) / sizeof(empty[0]); i++) cJSON_AddItemToObject(d, empty[i], cJSON_CreateArray());

    cJSON *attr = cJSON_CreateObject();
    cJSON_AddStringToObject(attr, "name", "Orvo desk robot");
    cJSON_AddStringToObject(attr, "url", "https://www.home-assistant.io/integrations/wyoming/");

    cJSON *mic = cJSON_CreateObject();
    cJSON_AddStringToObject(mic, "name", "orvo-mic");
    cJSON_AddItemToObject(mic, "attribution", cJSON_Duplicate(attr, 1));
    cJSON_AddBoolToObject(mic, "installed", 1);
    cJSON_AddStringToObject(mic, "description", "ES8311 onboard microphone");
    cJSON_AddNullToObject(mic, "version");
    cJSON *mf = cJSON_AddObjectToObject(mic, "mic_format");
    cJSON_AddNumberToObject(mf, "rate", ORVO_MIC_RATE);
    cJSON_AddNumberToObject(mf, "width", 2);
    cJSON_AddNumberToObject(mf, "channels", 1);
    cJSON *mics = cJSON_AddArrayToObject(d, "mic");
    cJSON_AddItemToArray(mics, mic);

    cJSON *snd = cJSON_CreateObject();
    cJSON_AddStringToObject(snd, "name", "orvo-speaker");
    cJSON_AddItemToObject(snd, "attribution", cJSON_Duplicate(attr, 1));
    cJSON_AddBoolToObject(snd, "installed", 1);
    cJSON_AddStringToObject(snd, "description", "ES8311 + NS4150B speaker");
    cJSON_AddNullToObject(snd, "version");
    cJSON *sf = cJSON_AddObjectToObject(snd, "snd_format");
    cJSON_AddNumberToObject(sf, "rate", ORVO_SPK_RATE);
    cJSON_AddNumberToObject(sf, "width", 2);
    cJSON_AddNumberToObject(sf, "channels", 1);
    cJSON *snds = cJSON_AddArrayToObject(d, "snd");
    cJSON_AddItemToArray(snds, snd);

    cJSON *sat = cJSON_CreateObject();
    cJSON_AddStringToObject(sat, "name", g_sat.cfg.name);
    cJSON_AddItemToObject(sat, "attribution", attr);
    cJSON_AddBoolToObject(sat, "installed", 1);
    cJSON_AddStringToObject(sat, "description", g_sat.cfg.description ? g_sat.cfg.description : "Orvo");
    cJSON_AddStringToObject(sat, "version", "1.0.0");
    if (g_sat.cfg.area && g_sat.cfg.area[0]) cJSON_AddStringToObject(sat, "area", g_sat.cfg.area);
    else cJSON_AddNullToObject(sat, "area");
    cJSON_AddBoolToObject(sat, "has_vad", 0);
    cJSON_AddNullToObject(sat, "active_wake_words");
    cJSON_AddNullToObject(sat, "max_active_wake_words");
    cJSON_AddBoolToObject(sat, "supports_trigger", 0);
    cJSON_AddItemToObject(d, "satellite", sat);
    return d;
}

void sat_send_run_pipeline(void)
{
    if (g_sat.wake_off) { sat_log("wake word is off: waiting for a tap to talk"); return; }
    cJSON *d = cJSON_CreateObject();
    cJSON_AddStringToObject(d, "start_stage", "wake");
    cJSON_AddStringToObject(d, "end_stage", "tts");
    cJSON_AddBoolToObject(d, "restart_on_end", 1);
    if (g_sat.cfg.wake_word_name && g_sat.cfg.wake_word_name[0]) {
        cJSON *a = cJSON_AddArrayToObject(d, "wake_word_names");
        cJSON_AddItemToArray(a, cJSON_CreateString(g_sat.cfg.wake_word_name));
    }
    sat_log("-> run-pipeline (wake -> tts, restart_on_end)");
    sat_send_event("run-pipeline", d, NULL, 0);
}

