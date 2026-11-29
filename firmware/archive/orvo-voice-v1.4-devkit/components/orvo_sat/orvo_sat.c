// orvo_sat.c -- Wyoming satellite for Home Assistant (see orvo_sat.h).
// Written against POSIX sockets + pthreads so the exact same file runs on the ESP32-P4
// (lwIP + FreeRTOS pthreads) and on Linux (tools/sim, driven by a fake Home Assistant).
#include "orvo_sat.h"
#include <errno.h>
#include <math.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "wy_proto.h"

#define MAX_TIMERS 8
#define SPK_BLOCK 320               // 20 ms @ 16 kHz
#define RERUN_DELAY_MS 1500
#define MUTE_TAIL_MS 350

typedef struct {
    char id[48];
    char name[48];
    int64_t end_ms;
} sat_timer_t;

static struct {
    orvo_sat_cfg_t cfg;
    int listen_fd;
    // socket writes (mic thread + server thread + speaker thread)
    pthread_mutex_t wmu;
    int client_fd;                  // guarded by wmu
    volatile bool streaming;        // send mic audio-chunks
    volatile bool sat_running;      // HA sent run-satellite
    volatile uint32_t generation;   // bumps on every (dis)connect
    int64_t rerun_at_ms;
    int64_t t0_ms;
    // speaker ring (16 kHz mono)
    pthread_mutex_t rmu;
    pthread_cond_t r_data, r_space;
    int16_t *ring;
    int cap, head, count;
    bool remote_active;             // HA audio-start seen, "played" not yet sent
    bool remote_stop_pending;       // HA audio-stop seen
    volatile int64_t mute_until_ms;
    // resampler for the current HA audio stream
    int src_rate, src_width, src_ch;
    double rs_pos;
    float rs_prev;
    // timers / alarm
    sat_timer_t timers[MAX_TIMERS];
    int64_t alarm_until_ms, alarm_next_ms;
} S;

/* ------------------------------------------------------------------ utils */
static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void slog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void slog(const char *fmt, ...)
{
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (S.cfg.log) S.cfg.log(buf);
    else printf("orvo_sat: %s\n", buf);
}

static void post(face_voice_ev_t ev, const char *text)
{
    if (S.cfg.face) face_voice_post(S.cfg.face, ev, text);
}

static float level_from_rms(double rms, float floor_db, float span_db)
{
    double db = 20.0 * log10(rms / 32768.0 + 1e-9);
    float l = (float)((db - floor_db) / span_db);
    return l < 0.f ? 0.f : (l > 1.f ? 1.f : l);
}

static double rms16(const int16_t *s, int n)
{
    double acc = 0;
    for (int i = 0; i < n; i++) acc += (double)s[i] * s[i];
    return n ? sqrt(acc / n) : 0.0;
}

/* ------------------------------------------------------------------ sending */
static int send_event(const char *type, cJSON *data, const void *payload, uint32_t plen)
{
    pthread_mutex_lock(&S.wmu);
    int rc = -1;
    if (S.client_fd >= 0) {
        rc = wy_write_event(S.client_fd, type, data, payload, plen);
        if (rc) shutdown(S.client_fd, SHUT_RDWR);   // server thread will notice and clean up
    }
    pthread_mutex_unlock(&S.wmu);
    cJSON_Delete(data);
    return rc;
}

static void send_info(void)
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
    cJSON_AddStringToObject(sat, "name", S.cfg.name);
    cJSON_AddItemToObject(sat, "attribution", attr);
    cJSON_AddBoolToObject(sat, "installed", 1);
    cJSON_AddStringToObject(sat, "description", S.cfg.description ? S.cfg.description : "Orvo");
    cJSON_AddStringToObject(sat, "version", "1.0.0");
    if (S.cfg.area && S.cfg.area[0]) cJSON_AddStringToObject(sat, "area", S.cfg.area);
    else cJSON_AddNullToObject(sat, "area");
    cJSON_AddBoolToObject(sat, "has_vad", 0);
    cJSON_AddNullToObject(sat, "active_wake_words");
    cJSON_AddNullToObject(sat, "max_active_wake_words");
    cJSON_AddBoolToObject(sat, "supports_trigger", 0);
    cJSON_AddItemToObject(d, "satellite", sat);
    send_event("info", d, NULL, 0);
}

static void send_run_pipeline(void)
{
    cJSON *d = cJSON_CreateObject();
    cJSON_AddStringToObject(d, "start_stage", "wake");
    cJSON_AddStringToObject(d, "end_stage", "tts");
    cJSON_AddBoolToObject(d, "restart_on_end", 1);
    if (S.cfg.wake_word_name && S.cfg.wake_word_name[0]) {
        cJSON *a = cJSON_AddArrayToObject(d, "wake_word_names");
        cJSON_AddItemToArray(a, cJSON_CreateString(S.cfg.wake_word_name));
    }
    slog("-> run-pipeline (wake -> tts, restart_on_end)");
    send_event("run-pipeline", d, NULL, 0);
}

/* ------------------------------------------------------------------ speaker ring */
static void ring_clear_locked(void)
{
    S.head = S.count = 0;
    pthread_cond_broadcast(&S.r_space);
}

// push samples; if block, wait for space (aborts if the client changes). Returns pushed count.
static int ring_push(const int16_t *s, int n, bool block)
{
    uint32_t gen = S.generation;
    int done = 0;
    pthread_mutex_lock(&S.rmu);
    while (done < n) {
        int space = S.cap - S.count;
        if (space == 0) {
            if (!block || gen != S.generation) break;
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 200 * 1000000L;
            if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&S.r_space, &S.rmu, &ts);
            continue;
        }
        int tail = (S.head + S.count) % S.cap;
        int k = n - done;
        if (k > space) k = space;
        if (k > S.cap - tail) k = S.cap - tail;
        memcpy(S.ring + tail, s + done, (size_t)k * 2);
        S.count += k;
        done += k;
        pthread_cond_signal(&S.r_data);
    }
    pthread_mutex_unlock(&S.rmu);
    return done;
}

static void push_tone(float f1, float f2, int ms, float amp)
{
    int n = ORVO_SPK_RATE * ms / 1000;
    int16_t *b = malloc((size_t)n * 2);
    if (!b) return;
    for (int i = 0; i < n; i++) {
        float t = (float)i / ORVO_SPK_RATE, f = i < n / 2 ? f1 : f2;
        float env = fminf(1.f, fminf(i / 80.f, (n - i) / 160.f));
        b[i] = (int16_t)(amp * env * sinf(6.2831853f * f * t));
    }
    ring_push(b, n, false);
    free(b);
}

// HA audio (any rate/width/channels) -> 16 kHz mono int16 -> ring
static void push_remote_audio(const uint8_t *p, uint32_t bytes)
{
    int w = S.src_width, ch = S.src_ch;
    if (w < 1 || w > 4 || ch < 1) return;
    int frames = (int)(bytes / (uint32_t)(w * ch));
    if (frames <= 0) return;
    float *mono = malloc((size_t)frames * sizeof(float));
    if (!mono) return;
    for (int i = 0; i < frames; i++) {
        float acc = 0.f;
        for (int c = 0; c < ch; c++) {
            const uint8_t *q = p + ((size_t)i * ch + c) * w;
            int32_t v;
            if (w == 1) v = ((int32_t)q[0] - 128) << 8;
            else if (w == 2) v = (int16_t)(q[0] | (q[1] << 8));
            else if (w == 3) v = ((int32_t)((q[0] << 8) | (q[1] << 16) | ((uint32_t)q[2] << 24))) >> 16;
            else v = ((int32_t)((uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24))) >> 16;
            acc += (float)v;
        }
        mono[i] = acc / ch;
    }
    int rate = S.src_rate > 0 ? S.src_rate : ORVO_SPK_RATE;
    double step = (double)rate / ORVO_SPK_RATE;
    int maxo = (int)(frames / step) + 4;
    int16_t *out = malloc((size_t)maxo * 2);
    if (!out) { free(mono); return; }
    int no = 0;
    if (rate == ORVO_SPK_RATE) {
        for (int i = 0; i < frames; i++) out[no++] = (int16_t)mono[i];
    } else {
        double pos = S.rs_pos;
        while (pos < frames - 1 && no < maxo) {
            int i = (int)floor(pos);
            float fr = (float)(pos - i);
            float a = i < 0 ? S.rs_prev : mono[i], b = mono[i + 1];
            float v = a + (b - a) * fr;
            out[no++] = (int16_t)(v > 32767.f ? 32767.f : (v < -32768.f ? -32768.f : v));
            pos += step;
        }
        S.rs_pos = pos - frames;
        S.rs_prev = mono[frames - 1];
    }
    ring_push(out, no, true);
    free(out);
    free(mono);
}

static void remote_audio_start(int rate, int width, int ch)
{
    pthread_mutex_lock(&S.rmu);
    bool was = S.remote_active;
    S.remote_active = true;
    S.remote_stop_pending = false;
    pthread_mutex_unlock(&S.rmu);
    S.src_rate = rate; S.src_width = width; S.src_ch = ch;
    S.rs_pos = 0.0; S.rs_prev = 0.f;
    if (!was) {
        slog("<- audio-start %d Hz, %d-bit, %d ch (reply audio)", rate, width * 8, ch);
        post(FV_EV_TTS_START, NULL);
    }
}

/* ------------------------------------------------------------------ timers */
static void timer_set(const char *id, const char *name, double secs)
{
    int slot = -1;
    for (int i = 0; i < MAX_TIMERS; i++) {
        if (S.timers[i].id[0] && !strcmp(S.timers[i].id, id)) { slot = i; break; }
        if (slot < 0 && !S.timers[i].id[0]) slot = i;
    }
    if (slot < 0) return;
    snprintf(S.timers[slot].id, sizeof(S.timers[slot].id), "%s", id);
    snprintf(S.timers[slot].name, sizeof(S.timers[slot].name), "%s", name ? name : "");
    S.timers[slot].end_ms = now_ms() + (int64_t)(secs * 1000.0);
}

static void timer_del(const char *id)
{
    for (int i = 0; i < MAX_TIMERS; i++)
        if (S.timers[i].id[0] && !strcmp(S.timers[i].id, id)) S.timers[i].id[0] = 0;
}

int orvo_sat_active_timers(void)
{
    int n = 0;
    for (int i = 0; i < MAX_TIMERS; i++) n += S.timers[i].id[0] != 0;
    return n;
}

bool orvo_sat_connected(void) { return S.client_fd >= 0; }
bool orvo_sat_streaming(void) { return S.streaming && S.client_fd >= 0; }

/* ------------------------------------------------------------------ incoming events */
static void handle_event(const wy_event_t *ev)
{
    const char *t = ev->type;
    if (!strcmp(t, "audio-chunk")) {
        pthread_mutex_lock(&S.rmu);
        bool active = S.remote_active;
        pthread_mutex_unlock(&S.rmu);
        if (!active) remote_audio_start((int)wy_get_num(ev, "rate", 22050), (int)wy_get_num(ev, "width", 2),
                                        (int)wy_get_num(ev, "channels", 1));
        if (ev->payload) push_remote_audio(ev->payload, ev->payload_len);
        return;
    }
    if (strcmp(t, "ping") && strcmp(t, "pong") && strcmp(t, "audio-start")) slog("<- %s", t);
    if (!strcmp(t, "describe")) {
        send_info();
    } else if (!strcmp(t, "ping")) {
        cJSON *d = cJSON_CreateObject();
        const char *txt = wy_get_str(ev, "text", NULL);
        if (txt) cJSON_AddStringToObject(d, "text", txt);
        send_event("pong", d, NULL, 0);
    } else if (!strcmp(t, "run-satellite")) {
        S.sat_running = true;
        S.streaming = true;
        post(FV_EV_CONNECTED, NULL);
        send_run_pipeline();
    } else if (!strcmp(t, "pause-satellite")) {
        S.sat_running = false;
        S.streaming = false;
        S.rerun_at_ms = 0;
    } else if (!strcmp(t, "detection")) {
        slog("   wake word: %s", wy_get_str(ev, "name", "?"));
        post(FV_EV_WAKE, wy_get_str(ev, "name", NULL));
        if (S.cfg.wake_sound) push_tone(880.f, 1320.f, 110, 5000.f);
    } else if (!strcmp(t, "transcribe")) {
        post(FV_EV_STT_START, NULL);
    } else if (!strcmp(t, "voice-started")) {
        post(FV_EV_VOICE_START, NULL);
    } else if (!strcmp(t, "voice-stopped")) {
        post(FV_EV_VOICE_STOP, NULL);
    } else if (!strcmp(t, "transcript")) {
        slog("   you said: \"%s\"", wy_get_str(ev, "text", ""));
        post(FV_EV_TRANSCRIPT, wy_get_str(ev, "text", ""));
    } else if (!strcmp(t, "synthesize")) {
        slog("   reply: \"%s\"", wy_get_str(ev, "text", ""));
        post(FV_EV_RESPONSE, wy_get_str(ev, "text", ""));
    } else if (!strcmp(t, "audio-start")) {
        remote_audio_start((int)wy_get_num(ev, "rate", 22050), (int)wy_get_num(ev, "width", 2),
                           (int)wy_get_num(ev, "channels", 1));
    } else if (!strcmp(t, "audio-stop")) {
        pthread_mutex_lock(&S.rmu);
        if (S.remote_active) S.remote_stop_pending = true;
        pthread_cond_signal(&S.r_data);
        pthread_mutex_unlock(&S.rmu);
    } else if (!strcmp(t, "error")) {
        char msg[200];
        snprintf(msg, sizeof(msg), "%s: %s", wy_get_str(ev, "code", "error"), wy_get_str(ev, "text", ""));
        slog("   pipeline error %s", msg);
        post(FV_EV_ERROR, msg);
        // HA does not auto-restart a pipeline that failed: ask again shortly.
        if (S.sat_running) S.rerun_at_ms = now_ms() + RERUN_DELAY_MS;
    } else if (!strcmp(t, "timer-started") || !strcmp(t, "timer-updated")) {
        double secs = wy_get_num(ev, "total_seconds", 0);
        timer_set(wy_get_str(ev, "id", "?"), wy_get_str(ev, "name", ""), secs);
        if (!strcmp(t, "timer-started")) {
            char m[64];
            snprintf(m, sizeof(m), "%.0f s", secs);
            post(FV_EV_TIMER_STARTED, m);
        }
    } else if (!strcmp(t, "timer-cancelled")) {
        timer_del(wy_get_str(ev, "id", "?"));
        post(FV_EV_TIMER_CANCELLED, NULL);
    } else if (!strcmp(t, "timer-finished")) {
        timer_del(wy_get_str(ev, "id", "?"));
        S.alarm_until_ms = now_ms() + 6000;
        S.alarm_next_ms = 0;
        post(FV_EV_TIMER_FINISHED, NULL);
    }
}

/* ------------------------------------------------------------------ threads */
static void drop_client(const char *why)
{
    pthread_mutex_lock(&S.wmu);
    if (S.client_fd >= 0) {
        close(S.client_fd);
        S.client_fd = -1;
    }
    S.generation++;
    pthread_mutex_unlock(&S.wmu);
    S.streaming = false;
    S.sat_running = false;
    S.rerun_at_ms = 0;
    pthread_mutex_lock(&S.rmu);
    bool had_remote = S.remote_active;
    S.remote_active = S.remote_stop_pending = false;
    ring_clear_locked();
    pthread_mutex_unlock(&S.rmu);
    slog("Home Assistant disconnected (%s)%s", why, had_remote ? ", reply audio dropped" : "");
    post(FV_EV_DISCONNECTED, NULL);
}

static void *server_thread(void *arg)
{
    (void)arg;
    wy_reader_t *rd = calloc(1, sizeof(*rd));
    for (;;) {
        int64_t n = now_ms();
        if (S.rerun_at_ms && n >= S.rerun_at_ms) {
            S.rerun_at_ms = 0;
            if (S.sat_running) send_run_pipeline();
        }
        if (S.alarm_until_ms) {
            if (n >= S.alarm_until_ms) S.alarm_until_ms = 0;
            else if (n >= S.alarm_next_ms) {
                push_tone(988.f, 1319.f, 260, 9000.f);
                S.alarm_next_ms = n + 700;
            }
        }
        int cfd = S.client_fd;
        if (cfd >= 0 && wy_reader_has_buffered(rd)) {
            wy_event_t ev;
            int rc = wy_read_event(rd, &ev);
            if (rc <= 0) drop_client(rc == 0 ? "closed" : "read error");
            else { handle_event(&ev); wy_event_free(&ev); }
            continue;
        }
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(S.listen_fd, &rf);
        int maxfd = S.listen_fd;
        if (cfd >= 0) { FD_SET(cfd, &rf); if (cfd > maxfd) maxfd = cfd; }
        struct timeval tv = {0, 100 * 1000};
        int sr = select(maxfd + 1, &rf, NULL, NULL, &tv);
        if (sr < 0) { if (errno != EINTR) usleep(100 * 1000); continue; }
        if (sr == 0) continue;
        if (FD_ISSET(S.listen_fd, &rf)) {
            struct sockaddr_in peer;
            socklen_t pl = sizeof(peer);
            int nfd = accept(S.listen_fd, (struct sockaddr *)&peer, &pl);
            if (nfd >= 0) {
                if (S.client_fd >= 0) drop_client("replaced by new connection");
                int one = 1;
                setsockopt(nfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
                pthread_mutex_lock(&S.wmu);
                S.client_fd = nfd;
                S.generation++;
                pthread_mutex_unlock(&S.wmu);
                wy_reader_init(rd, nfd);
                uint32_t ip = ntohl(peer.sin_addr.s_addr);
                slog("Home Assistant connected from %u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16) & 255,
                     (unsigned)(ip >> 8) & 255, (unsigned)ip & 255);
            }
            continue;
        }
        if (cfd >= 0 && FD_ISSET(cfd, &rf)) {
            wy_event_t ev;
            int rc = wy_read_event(rd, &ev);
            if (rc <= 0) drop_client(rc == 0 ? "closed" : "read error");
            else { handle_event(&ev); wy_event_free(&ev); }
        }
    }
    return NULL;
}

static void *mic_thread(void *arg)
{
    (void)arg;
    int n = S.cfg.mic_chunk_samples;
    int16_t *buf = malloc((size_t)n * 2);
    int64_t sent = 0;
    for (;;) {
        int got = S.cfg.audio.mic_read ? S.cfg.audio.mic_read(buf, n, S.cfg.audio.ctx) : 0;
        if (got <= 0) { usleep(10 * 1000); continue; }
        if (S.cfg.face) face_voice_set_mic_level(S.cfg.face, level_from_rms(rms16(buf, got), -58.f, 40.f));
        if (!S.streaming) continue;
        pthread_mutex_lock(&S.rmu);
        bool speaking = S.remote_active;
        pthread_mutex_unlock(&S.rmu);
        bool muted = S.cfg.mute_mic_while_speaking && (speaking || now_ms() < S.mute_until_ms || S.alarm_until_ms);
        if (muted) memset(buf, 0, (size_t)got * 2);   // keep the stream (and HA's ping timer) alive
        cJSON *d = cJSON_CreateObject();
        cJSON_AddNumberToObject(d, "rate", ORVO_MIC_RATE);
        cJSON_AddNumberToObject(d, "width", 2);
        cJSON_AddNumberToObject(d, "channels", 1);
        cJSON_AddNumberToObject(d, "timestamp", (double)(sent * 1000 / ORVO_MIC_RATE));
        send_event("audio-chunk", d, buf, (uint32_t)got * 2);
        sent += got;
    }
    return NULL;
}

static void *spk_thread(void *arg)
{
    (void)arg;
    int16_t blk[SPK_BLOCK];
    bool open = false;
    int64_t idle_since = 0;
    for (;;) {
        pthread_mutex_lock(&S.rmu);
        if (S.count == 0 && !S.remote_stop_pending) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 50 * 1000000L;
            if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&S.r_data, &S.rmu, &ts);
        }
        if (S.count > 0) {
            int k = S.count < SPK_BLOCK ? S.count : SPK_BLOCK;
            for (int i = 0; i < k; i++) blk[i] = S.ring[(S.head + i) % S.cap];
            S.head = (S.head + k) % S.cap;
            S.count -= k;
            bool remote = S.remote_active;
            pthread_cond_broadcast(&S.r_space);
            pthread_mutex_unlock(&S.rmu);
            if (!open) { if (S.cfg.audio.spk_begin) S.cfg.audio.spk_begin(S.cfg.audio.ctx); open = true; }
            if (remote && S.cfg.face) face_voice_set_talk_level(S.cfg.face, level_from_rms(rms16(blk, k), -46.f, 32.f));
            if (S.cfg.audio.spk_write) S.cfg.audio.spk_write(blk, k, S.cfg.audio.ctx);
            idle_since = 0;
            continue;
        }
        if (S.remote_stop_pending) {           // ring drained after HA's audio-stop
            S.remote_stop_pending = false;
            S.remote_active = false;
            pthread_mutex_unlock(&S.rmu);
            if (open && S.cfg.audio.spk_end) S.cfg.audio.spk_end(S.cfg.audio.ctx);
            open = false;
            if (S.cfg.face) face_voice_set_talk_level(S.cfg.face, 0.f);
            S.mute_until_ms = now_ms() + MUTE_TAIL_MS;
            slog("-> played");
            send_event("played", NULL, NULL, 0);
            post(FV_EV_TTS_END, NULL);
            continue;
        }
        pthread_mutex_unlock(&S.rmu);
        if (open) {                            // close the speaker after local sounds
            int64_t n = now_ms();
            if (!idle_since) idle_since = n;
            else if (n - idle_since > 400) {
                if (S.cfg.audio.spk_end) S.cfg.audio.spk_end(S.cfg.audio.ctx);
                open = false;
            }
        }
    }
    return NULL;
}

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
    memset(&S, 0, sizeof(S));
    S.cfg = *cfg;
    if (S.cfg.mic_chunk_samples <= 0) S.cfg.mic_chunk_samples = 1024;
    if (S.cfg.spk_buffer_seconds <= 0) S.cfg.spk_buffer_seconds = 30;
    S.client_fd = -1;
    S.t0_ms = now_ms();
    pthread_mutex_init(&S.wmu, NULL);
    pthread_mutex_init(&S.rmu, NULL);
    pthread_cond_init(&S.r_data, NULL);
    pthread_cond_init(&S.r_space, NULL);
    S.cap = ORVO_SPK_RATE * S.cfg.spk_buffer_seconds;
    S.ring = malloc((size_t)S.cap * 2);
    if (!S.ring) { slog("no memory for %d s speaker buffer", S.cfg.spk_buffer_seconds); return -1; }

    S.listen_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (S.listen_fd < 0) { slog("socket() failed: %d", errno); return -1; }
    int one = 1;
    setsockopt(S.listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)S.cfg.port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(S.listen_fd, (struct sockaddr *)&a, sizeof(a)) < 0) { slog("bind(%d) failed: %d", S.cfg.port, errno); return -1; }
    if (listen(S.listen_fd, 2) < 0) { slog("listen failed: %d", errno); return -1; }
    slog("Wyoming satellite '%s' listening on tcp/%d", S.cfg.name, S.cfg.port);
    if (spawn(server_thread, 8192) || spawn(mic_thread, 6144) || spawn(spk_thread, 6144)) {
        slog("thread start failed");
        return -1;
    }
    return 0;
}
