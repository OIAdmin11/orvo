// sat_events.c -- incoming Wyoming events from Home Assistant (timer-* events: sat_timer.c).
#include "sat_priv.h"

/* ------------------------------------------------------------------ incoming events */
void sat_handle_event(const wy_event_t *ev)
{
    const char *t = ev->type;
    if (!strcmp(t, "audio-chunk")) {
        pthread_mutex_lock(&g_sat.rmu);
        bool active = g_sat.remote_active;
        pthread_mutex_unlock(&g_sat.rmu);
        if (!active) sat_remote_audio_start((int)wy_get_num(ev, "rate", 22050), (int)wy_get_num(ev, "width", 2),
                                        (int)wy_get_num(ev, "channels", 1));
        if (ev->payload && !g_sat.drop_reply) sat_push_remote_audio(ev->payload, ev->payload_len);
        return;
    }
    if (sat_timer_event(ev)) { sat_log("<- %s", ev->type); return; }
    if (strcmp(t, "ping") && strcmp(t, "pong") && strcmp(t, "audio-start")) sat_log("<- %s", t);
    if (!strcmp(t, "describe")) {
        sat_send_event("info", sat_info_json(), NULL, 0);
    } else if (!strcmp(t, "ping")) {
        cJSON *d = cJSON_CreateObject();
        const char *txt = wy_get_str(ev, "text", NULL);
        if (txt) cJSON_AddStringToObject(d, "text", txt);
        sat_send_event("pong", d, NULL, 0);
    } else if (!strcmp(t, "run-satellite")) {
        g_sat.sat_running = true;
        g_sat.streaming = true;
        sat_post(FV_EV_CONNECTED, NULL);
        sat_send_run_pipeline();
    } else if (!strcmp(t, "pause-satellite")) {
        g_sat.sat_running = false;
        g_sat.streaming = false;
        g_sat.rerun_at_ms = 0;
        sat_vad_on_idle();
    } else if (!strcmp(t, "detection")) {
        sat_log("   wake word: %s", wy_get_str(ev, "name", "?"));
        sat_timer_on_wake();                        // ringing: the wake word alone dismisses it
        sat_post(FV_EV_WAKE, wy_get_str(ev, "name", NULL));
        if (g_sat.cfg.wake_sound) {
            // With the gate off, a 300 ms mute is a perceptible delay. With it on, silence is
            // already being sent, and this keeps the wake chime from looking like speech.
            if (sat_vad_gated()) g_sat.mute_until_ms = sat_now_ms() + 300;
            sat_push_tone(880.f, 1320.f, 110, 5000.f);
        }
    } else if (!strcmp(t, "transcribe")) {
        sat_vad_on_listen();
        sat_post(FV_EV_STT_START, NULL);
    } else if (!strcmp(t, "voice-started")) {
        sat_post(FV_EV_VOICE_START, NULL);
    } else if (!strcmp(t, "voice-stopped")) {
        sat_post(FV_EV_VOICE_STOP, NULL);
    } else if (!strcmp(t, "transcript")) {
        sat_log("   you said: \"%s\"", wy_get_str(ev, "text", ""));
        sat_timer_on_transcript(wy_get_str(ev, "text", ""));
        sat_post(FV_EV_TRANSCRIPT, wy_get_str(ev, "text", ""));
        sat_vad_on_idle();
        g_sat.talk_until_ms = 0;                    // tap-to-talk: heard it, stop listening
    } else if (!strcmp(t, "synthesize")) {
        sat_log("   reply: \"%s\"%s", wy_get_str(ev, "text", ""), g_sat.drop_reply ? " (not played: alarm dismissed)" : "");
        if (!g_sat.drop_reply) sat_post(FV_EV_RESPONSE, wy_get_str(ev, "text", ""));
    } else if (!strcmp(t, "audio-start")) {
        sat_remote_audio_start((int)wy_get_num(ev, "rate", 22050), (int)wy_get_num(ev, "width", 2),
                           (int)wy_get_num(ev, "channels", 1));
    } else if (!strcmp(t, "audio-stop")) {
        pthread_mutex_lock(&g_sat.rmu);
        if (g_sat.remote_active) g_sat.remote_stop_pending = true;
        pthread_cond_signal(&g_sat.r_data);
        pthread_mutex_unlock(&g_sat.rmu);
    } else if (!strcmp(t, "error")) {
        char msg[200];
        snprintf(msg, sizeof(msg), "%s: %s", wy_get_str(ev, "code", "error"), wy_get_str(ev, "text", ""));
        sat_log("   pipeline error %s", msg);
        g_sat.drop_reply = false;
        sat_vad_on_idle();
        sat_post(FV_EV_ERROR, msg);
        // HA does not auto-restart a pipeline that failed: ask again shortly.
        if (g_sat.sat_running) g_sat.rerun_at_ms = sat_now_ms() + RERUN_DELAY_MS;
    }
}

