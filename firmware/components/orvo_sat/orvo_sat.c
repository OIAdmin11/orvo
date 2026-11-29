// orvo_sat.c -- Wyoming satellite for Home Assistant (see orvo_sat.h): state, utilities, public API,
// start-up. Written against POSIX sockets + pthreads so the same code runs on the ESP32-P4 (lwIP +
// FreeRTOS pthreads) and on Linux (tools/sim, driven by a fake Home Assistant). Module map: sat_priv.h.
#include "sat_priv.h"

sat_state_t g_sat;

/* ------------------------------------------------------------------ utils */
int64_t sat_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void sat_log(const char *fmt, ...)
{
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_sat.cfg.log) g_sat.cfg.log(buf);
    else printf("orvo_sat: %s\n", buf);
}

void sat_post(face_voice_ev_t ev, const char *text)
{
    if (g_sat.cfg.face) face_voice_post(g_sat.cfg.face, ev, text);
}

float sat_level_from_rms(double rms, float floor_db, float span_db)
{
    double db = 20.0 * log10(rms / 32768.0 + 1e-9);
    float l = (float)((db - floor_db) / span_db);
    return l < 0.f ? 0.f : (l > 1.f ? 1.f : l);
}

double sat_rms16(const int16_t *s, int n)
{
    double acc = 0;
    for (int i = 0; i < n; i++) acc += (double)s[i] * s[i];
    return n ? sqrt(acc / n) : 0.0;
}

int orvo_sat_active_timers(void)
{
    int n = 0;
    for (int i = 0; i < MAX_TIMERS; i++) n += g_sat.timers[i].id[0] != 0;
    return n;
}

bool orvo_sat_connected(void) { return g_sat.client_fd >= 0; }

uint32_t orvo_sat_ha_ip(void)
{
    static uint32_t s_last;                 // keep the last one through a reconnect
    pthread_mutex_lock(&g_sat.wmu);
    if (g_sat.client_fd >= 0) {
        struct sockaddr_in a;
        socklen_t l = sizeof(a);
        if (getpeername(g_sat.client_fd, (struct sockaddr *)&a, &l) == 0 && a.sin_family == AF_INET) s_last = ntohl(a.sin_addr.s_addr);
    }
    uint32_t ip = s_last;
    pthread_mutex_unlock(&g_sat.wmu);
    return ip;
}

void orvo_sat_set_mic(bool on)
{
    if (g_sat.mic_off == !on) return;
    g_sat.mic_off = !on;
    sat_log("microphone %s", on ? "on" : "OFF (only silence is sent)");
}

void orvo_sat_set_wake(bool on)
{
    if (g_sat.wake_off == !on) return;
    g_sat.wake_off = !on;
    sat_log("wake word %s", on ? "on" : "off (tap Orvo's face to talk)");
    if (on && g_sat.sat_running) g_sat.rerun_at_ms = sat_now_ms() + 200;   // start listening for it again
}

bool orvo_sat_talk(void)
{
    if (!g_sat.wake_off || g_sat.mic_off || g_sat.client_fd < 0 || !g_sat.sat_running) return false;
    cJSON *d = cJSON_CreateObject();
    cJSON_AddStringToObject(d, "start_stage", "asr");
    cJSON_AddStringToObject(d, "end_stage", "tts");
    cJSON_AddBoolToObject(d, "restart_on_end", 0);
    g_sat.talk_until_ms = sat_now_ms() + 15000;
    sat_log("-> run-pipeline (tap to talk: asr -> tts)");
    sat_send_event("run-pipeline", d, NULL, 0);
    sat_post(FV_EV_WAKE, "tap");
    return true;
}
bool orvo_sat_streaming(void) { return g_sat.streaming && g_sat.client_fd >= 0; }

/* ------------------------------------------------------------------ start */
void orvo_sat_default_cfg(orvo_sat_cfg_t *c)
{
    memset(c, 0, sizeof(*c));
    c->name = "Orvo";
    c->description = "Orvo desk robot (ESP32-P4 Wyoming satellite)";
    c->port = 10700;
    c->wake_sound = true;
    c->mute_mic_while_speaking = true;
    c->spk_buffer_seconds = 30;
    c->mic_chunk_samples = 1024;
}

static int spawn(void *(*fn)(void *), size_t stack)
{
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, stack);
    pthread_t th;
    int rc = pthread_create(&th, &at, fn, NULL);
    pthread_attr_destroy(&at);
    if (!rc) pthread_detach(th);
    return rc;
}

int orvo_sat_start(const orvo_sat_cfg_t *cfg)
{
    bool mic_off = g_sat.mic_off, wake_off = g_sat.wake_off;     // Settings may have spoken before the start
    memset(&g_sat, 0, sizeof(g_sat));
    g_sat.mic_off = mic_off;
    g_sat.wake_off = wake_off;
    g_sat.cfg = *cfg;
    if (g_sat.cfg.mic_chunk_samples <= 0) g_sat.cfg.mic_chunk_samples = 1024;
    if (g_sat.cfg.spk_buffer_seconds <= 0) g_sat.cfg.spk_buffer_seconds = 30;
    g_sat.client_fd = -1;
    g_sat.t0_ms = sat_now_ms();
    pthread_mutex_init(&g_sat.wmu, NULL);
    pthread_mutex_init(&g_sat.rmu, NULL);
    pthread_cond_init(&g_sat.r_data, NULL);
    pthread_cond_init(&g_sat.r_space, NULL);
    g_sat.cap = ORVO_SPK_RATE * g_sat.cfg.spk_buffer_seconds;
    g_sat.ring = malloc((size_t)g_sat.cap * 2);
    g_sat.rs_mono = malloc(SAT_RS_BLOCK * sizeof(float) + SAT_RS_OUT * sizeof(int16_t));
    if (!g_sat.rs_mono) { sat_log("no memory for the resampler"); return -1; }
    g_sat.rs_out = (int16_t *)(g_sat.rs_mono + SAT_RS_BLOCK);
    if (!g_sat.ring) { sat_log("no memory for %d s speaker buffer", g_sat.cfg.spk_buffer_seconds); return -1; }
    sat_vad_init();

    g_sat.listen_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_sat.listen_fd < 0) { sat_log("socket() failed: %d", errno); return -1; }
    int one = 1;
    setsockopt(g_sat.listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)g_sat.cfg.port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(g_sat.listen_fd, (struct sockaddr *)&a, sizeof(a)) < 0) { sat_log("bind(%d) failed: %d", g_sat.cfg.port, errno); return -1; }
    if (listen(g_sat.listen_fd, 2) < 0) { sat_log("listen failed: %d", errno); return -1; }
    sat_log("Wyoming satellite '%s' listening on tcp/%d", g_sat.cfg.name, g_sat.cfg.port);
    if (spawn(sat_server_thread, 8192) || spawn(sat_mic_thread, 6144) || spawn(sat_spk_thread, 6144)) {
        sat_log("thread start failed");
        return -1;
    }
    return 0;
}
