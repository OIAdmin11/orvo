// sat_vad.c -- optional post-wake listen gate (Settings > Voice > Time to speak).
//
// Off (the default) is a no-op: mic audio goes to Home Assistant immediately, as in v1.5.8.
// Short / Normal / Patient hold the listen open until the user starts talking. HA (not Orvo)
// still ends the command: the satellite advertises has_vad=0, and HA runs VoiceCommandSegmenter
// (0.3 s of speech starts a command, then 0.7 s of silence in Default, or 1.25 s in Relaxed,
// ends it). While the gate is waiting, this module sends silence so a pause after "Hey Orvo"
// does not look like a finished command, and flushes a short pre-roll when speech starts so
// the first syllable is not lost. After the chosen wait with no speech, an audio-stop ends
// the listen cleanly.
#include "sat_priv.h"

#define HOLD_MS 280
#define SPEECH_MS 180
#define RESET_MS 400
#define THRESH 450.0            // RMS, about -37 dBFS (16-bit)
#define PREROLL_MS 320
#define PREROLL_N (ORVO_MIC_RATE * PREROLL_MS / 1000)

enum { ST_OFF, ST_WAIT, ST_OPEN };

static const int k_wait_ms[ORVO_LISTEN_COUNT] = { 0, 4000, 8000, 15000 };
static const char *k_wait_name[ORVO_LISTEN_COUNT] = { "off", "short", "normal", "patient" };

static struct {
    pthread_mutex_t mu;
    int st;
    int wait_ms;
    int64_t t0;
    int speech_ms, silence_ms;
    bool stop_sent;
    int16_t *pre;
    int pre_i, pre_n;
} v = { .mu = PTHREAD_MUTEX_INITIALIZER, .wait_ms = 0 };

static orvo_listen_wait_t clamp_wait(orvo_listen_wait_t w)
{
    return (w < 0 || w >= ORVO_LISTEN_COUNT) ? ORVO_LISTEN_OFF : w;
}

void sat_vad_init(void)
{
    pthread_mutex_lock(&v.mu);
    v.st = ST_OFF;
    v.speech_ms = v.silence_ms = 0;
    v.stop_sent = false;
    v.pre_i = v.pre_n = 0;
    pthread_mutex_unlock(&v.mu);
}

void sat_vad_set_wait(orvo_listen_wait_t w)
{
    w = clamp_wait(w);
    pthread_mutex_lock(&v.mu);
    v.wait_ms = k_wait_ms[w];
    if (v.wait_ms <= 0) v.st = ST_OFF;     // drop an in-flight gate if switched to Off
    int wait = v.wait_ms;
    pthread_mutex_unlock(&v.mu);
    if (wait <= 0) sat_log("listen wait: off (no extra wait after the wake word)");
    else sat_log("listen wait: %s (%d s to start talking)", k_wait_name[w], wait / 1000);
}

void orvo_sat_set_listen_wait(orvo_listen_wait_t w) { sat_vad_set_wait(w); }

bool sat_vad_gated(void)
{
    pthread_mutex_lock(&v.mu);
    bool on = v.wait_ms > 0;
    pthread_mutex_unlock(&v.mu);
    return on;
}

void sat_vad_on_listen(void)
{
    pthread_mutex_lock(&v.mu);
    int wait = v.wait_ms;
    if (wait <= 0) {
        v.st = ST_OFF;
        pthread_mutex_unlock(&v.mu);
        return;
    }
    if (!v.pre) v.pre = malloc((size_t)PREROLL_N * 2);   // only while the gate is in use
    v.st = ST_WAIT;
    v.t0 = sat_now_ms();
    v.speech_ms = v.silence_ms = 0;
    v.stop_sent = false;
    v.pre_i = v.pre_n = 0;
    pthread_mutex_unlock(&v.mu);
    sat_log("listen wait: waiting up to %d s for you to start talking", wait / 1000);
}

void sat_vad_on_idle(void)
{
    pthread_mutex_lock(&v.mu);
    v.st = ST_OFF;
    pthread_mutex_unlock(&v.mu);
}

static void pre_push(const int16_t *s, int n)
{
    if (!v.pre || n <= 0) return;
    if (n > PREROLL_N) { s += n - PREROLL_N; n = PREROLL_N; }
    int first = n > PREROLL_N - v.pre_i ? PREROLL_N - v.pre_i : n;
    memcpy(v.pre + v.pre_i, s, (size_t)first * 2);
    v.pre_i = (v.pre_i + first) % PREROLL_N;
    if (first < n) {
        memcpy(v.pre + v.pre_i, s + first, (size_t)(n - first) * 2);
        v.pre_i = (v.pre_i + (n - first)) % PREROLL_N;
    }
    v.pre_n += n;
    if (v.pre_n > PREROLL_N) v.pre_n = PREROLL_N;
}

static void pre_send(void)
{
    if (!v.pre || v.pre_n <= 0) return;
    int start = (v.pre_i - v.pre_n + PREROLL_N) % PREROLL_N;
    int n = v.pre_n;
    int first = n > PREROLL_N - start ? PREROLL_N - start : n;
    char d[96];
    snprintf(d, sizeof(d), "{\"rate\":%d,\"width\":2,\"channels\":1}", ORVO_MIC_RATE);
    sat_send_raw("audio-chunk", d, v.pre + start, (uint32_t)first * 2);
    if (first < n) sat_send_raw("audio-chunk", d, v.pre, (uint32_t)(n - first) * 2);
}

// Returns 1 if the caller should send audio-stop (listen timed out with no speech).
int sat_vad_filter(int16_t *buf, int n)
{
    if (n <= 0) return 0;
    int dt = n * 1000 / ORVO_MIC_RATE;
    if (dt < 1) dt = 1;
    enum { ACT_NONE, ACT_OPEN, ACT_STOP } act = ACT_NONE;
    int64_t waited = 0;

    pthread_mutex_lock(&v.mu);
    if (v.st != ST_WAIT) { pthread_mutex_unlock(&v.mu); return 0; }

    int64_t now = sat_now_ms();
    bool hold = (now - v.t0) < HOLD_MS;
    double rms = sat_rms16(buf, n);
    if (!hold && rms >= THRESH) { v.speech_ms += dt; v.silence_ms = 0; }
    else {
        v.silence_ms += dt;
        if (hold || v.silence_ms >= RESET_MS) v.speech_ms = 0;
    }

    if (!hold && v.speech_ms >= SPEECH_MS) {
        v.st = ST_OPEN;
        act = ACT_OPEN;
        waited = now - v.t0;
    } else if (!v.stop_sent && (now - v.t0) >= v.wait_ms) {
        v.st = ST_OFF;
        v.stop_sent = true;
        act = ACT_STOP;
        waited = now - v.t0;
        memset(buf, 0, (size_t)n * 2);
    } else {
        pre_push(buf, n);          // keep real audio; open flushes this then sends the current chunk
        memset(buf, 0, (size_t)n * 2);
    }
    pthread_mutex_unlock(&v.mu);

    if (act == ACT_OPEN) {
        sat_log("listen wait: speech started after %d ms", (int)waited);
        pre_send();
    } else if (act == ACT_STOP) {
        sat_log("listen wait: no speech after %d ms -- ending the listen", (int)waited);
        return 1;
    }
    return 0;
}
