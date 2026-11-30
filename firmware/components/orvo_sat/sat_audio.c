// sat_audio.c -- speaker ring (24 kHz mono), HA reply audio (any format -> 24 kHz), tones,
// and the microphone + speaker threads.
#include "sat_priv.h"

/* ------------------------------------------------------------------ speaker ring */
void sat_ring_clear_locked(void)
{
    g_sat.head = g_sat.count = 0;
    pthread_cond_broadcast(&g_sat.r_space);
}

// push samples; if block, wait for space (aborts if the client changes). Returns pushed count.
int sat_ring_push(const int16_t *s, int n, bool block)
{
    uint32_t gen = g_sat.generation;
    int done = 0;
    pthread_mutex_lock(&g_sat.rmu);
    while (done < n) {
        int space = g_sat.cap - g_sat.count;
        if (space == 0) {
            if (!block || gen != g_sat.generation) break;
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 200 * 1000000L;
            if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&g_sat.r_space, &g_sat.rmu, &ts);
            continue;
        }
        int tail = (g_sat.head + g_sat.count) % g_sat.cap;
        int k = n - done;
        if (k > space) k = space;
        if (k > g_sat.cap - tail) k = g_sat.cap - tail;
        memcpy(g_sat.ring + tail, s + done, (size_t)k * 2);
        g_sat.count += k;
        done += k;
        pthread_cond_signal(&g_sat.r_data);
    }
    pthread_mutex_unlock(&g_sat.rmu);
    return done;
}

void sat_push_tone(float f1, float f2, int ms, float amp)
{
    int n = ORVO_SPK_RATE * ms / 1000;
    int16_t *b = malloc((size_t)n * 2);
    if (!b) return;
    for (int i = 0; i < n; i++) {
        float t = (float)i / ORVO_SPK_RATE, f = i < n / 2 ? f1 : f2;
        float env = fminf(1.f, fminf(i / 80.f, (n - i) / 160.f));
        b[i] = (int16_t)(amp * env * sinf(6.2831853f * f * t));
    }
    sat_ring_push(b, n, false);
    free(b);
}

// HA audio (any rate/width/channels) -> 24 kHz mono int16 -> ring
// Cubic (Catmull-Rom) interpolation; a biquad low-pass is applied first when
// downsampling so energy above the 12 kHz Nyquist cannot alias into speech.
static inline float sat_hermite(float y0, float y1, float y2, float y3, float t)
{
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

static inline float sat_at(int i, const float *mono, int frames)
{
    if (i >= 0) return mono[i];
    if (i == -1) return g_sat.rs_hist[2];
    if (i == -2) return g_sat.rs_hist[1];
    return g_sat.rs_hist[0];
}

static void convert_block(const uint8_t *p, int frames, int w, int ch)
{
    float *mono = g_sat.rs_mono;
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
        float s = acc / ch;
        if (g_sat.rs_lp_on) {
            float y = g_sat.rs_lp_b0 * s + g_sat.rs_lp_z1;
            g_sat.rs_lp_z1 = g_sat.rs_lp_b1 * s - g_sat.rs_lp_a1 * y + g_sat.rs_lp_z2;
            g_sat.rs_lp_z2 = g_sat.rs_lp_b2 * s - g_sat.rs_lp_a2 * y;
            s = y;
        }
        mono[i] = s;
    }
    int rate = g_sat.src_rate > 0 ? g_sat.src_rate : ORVO_SPK_RATE;
    int16_t *out = g_sat.rs_out;
    const int maxo = SAT_RS_OUT;
    int no = 0;
    if (rate == ORVO_SPK_RATE) {
        for (int i = 0; i < frames; i++) {
            float v = mono[i];
            out[no++] = (int16_t)lrintf(v > 32767.f ? 32767.f : (v < -32768.f ? -32768.f : v));
        }
    } else {
        double step = (double)rate / ORVO_SPK_RATE, pos = g_sat.rs_pos;
        while (pos < frames - 2 && no < maxo) {
            int i = (int)floor(pos);
            float fr = (float)(pos - i);
            float v = sat_hermite(sat_at(i - 1, mono, frames), sat_at(i, mono, frames),
                                  sat_at(i + 1, mono, frames), sat_at(i + 2, mono, frames), fr);
            out[no++] = (int16_t)lrintf(v > 32767.f ? 32767.f : (v < -32768.f ? -32768.f : v));
            pos += step;
        }
        g_sat.rs_pos = pos - frames;
    }
    if (frames >= 3) {
        g_sat.rs_hist[0] = mono[frames - 3];
        g_sat.rs_hist[1] = mono[frames - 2];
        g_sat.rs_hist[2] = mono[frames - 1];
    } else {
        for (int i = 0; i < frames; i++) {
            g_sat.rs_hist[0] = g_sat.rs_hist[1];
            g_sat.rs_hist[1] = g_sat.rs_hist[2];
            g_sat.rs_hist[2] = mono[i];
        }
    }
    sat_ring_push(out, no, true);
}

// HA audio (any rate/width/channels) -> 24 kHz mono int16 -> ring. No allocation per chunk (fw
// <= 1.5.1 malloc'd two buffers per chunk from scarce internal RAM, which a TTS burst exhausted).
// A frame split across two chunks is carried over instead of shifting every later sample.
void sat_push_remote_audio(const uint8_t *p, uint32_t bytes)
{
    int w = g_sat.src_width, ch = g_sat.src_ch;
    if (w < 1 || w > 4 || ch < 1 || ch > 8 || !g_sat.rs_mono) return;
    int fb = w * ch;
    if (g_sat.rs_carry_n) {                         // finish the frame started in the last chunk
        int need = fb - g_sat.rs_carry_n;
        int k = (int)bytes < need ? (int)bytes : need;
        memcpy(g_sat.rs_carry + g_sat.rs_carry_n, p, (size_t)k);
        g_sat.rs_carry_n += k;
        p += k;
        bytes -= (uint32_t)k;
        if (g_sat.rs_carry_n < fb) return;
        convert_block(g_sat.rs_carry, 1, w, ch);
        g_sat.rs_carry_n = 0;
    }
    int frames = (int)(bytes / (uint32_t)fb);
    for (int done = 0; done < frames;) {
        int k = frames - done > SAT_RS_BLOCK ? SAT_RS_BLOCK : frames - done;
        convert_block(p + (size_t)done * fb, k, w, ch);
        done += k;
    }
    int rest = (int)(bytes - (uint32_t)frames * fb);
    if (rest) { memcpy(g_sat.rs_carry, p + (size_t)frames * fb, (size_t)rest); g_sat.rs_carry_n = rest; }
}

void sat_remote_audio_start(int rate, int width, int ch)
{
    pthread_mutex_lock(&g_sat.rmu);
    bool was = g_sat.remote_active;
    g_sat.remote_active = true;
    g_sat.remote_stop_pending = false;
    pthread_mutex_unlock(&g_sat.rmu);
    // anything outside 8..96 kHz is not speech audio we can resample (and would overrun rs_out)
    if (rate < 8000 || rate > 96000) { sat_log("ignoring reply audio at %d Hz", rate); width = 0; }
    g_sat.src_rate = rate; g_sat.src_width = width; g_sat.src_ch = ch;
    g_sat.rs_pos = 0.0; g_sat.rs_carry_n = 0;
    g_sat.rs_hist[0] = g_sat.rs_hist[1] = g_sat.rs_hist[2] = 0.f;
    g_sat.rs_lp_z1 = g_sat.rs_lp_z2 = 0.f;
    // anti-alias when the source is above the speaker rate (Piper is 22050, I2S is 24 kHz, so off)
    g_sat.rs_lp_on = (rate > ORVO_SPK_RATE);
    if (g_sat.rs_lp_on) {
        float w0 = 2.f * 3.14159265f * (0.45f * (float)ORVO_SPK_RATE) / (float)rate;
        float c = cosf(w0), s = sinf(w0), a = s / (2.f * 0.707f);
        float b0 = (1.f - c) * 0.5f, b1 = 1.f - c, b2 = (1.f - c) * 0.5f;
        float a0 = 1.f + a, a1 = -2.f * c, a2 = 1.f - a;
        g_sat.rs_lp_b0 = b0 / a0; g_sat.rs_lp_b1 = b1 / a0; g_sat.rs_lp_b2 = b2 / a0;
        g_sat.rs_lp_a1 = a1 / a0; g_sat.rs_lp_a2 = a2 / a0;
    }
    if (!was) {
        sat_log("<- audio-start %d Hz, %d-bit, %d ch (reply audio)", rate, width * 8, ch);
        sat_post(FV_EV_TTS_START, NULL);
    }
}


void *sat_mic_thread(void *arg)
{
    (void)arg;
    int n = g_sat.cfg.mic_chunk_samples;
    int16_t *buf = malloc((size_t)n * 2);
    int64_t sent = 0;
    int idle_reads = 0;
    for (;;) {
        int got = g_sat.cfg.audio.mic_read ? g_sat.cfg.audio.mic_read(buf, n, g_sat.cfg.audio.ctx) : 0;
        if (got <= 0) {
            if (++idle_reads == 200) sat_log("microphone gave no audio for 2 s");
            usleep(10 * 1000);
            continue;
        }
        idle_reads = 0;
        // mic off, or no wake word and nobody tapped to talk: nothing of the room leaves Orvo
        bool silent = g_sat.mic_off || (g_sat.wake_off && sat_now_ms() > g_sat.talk_until_ms);
        if (silent) memset(buf, 0, (size_t)got * 2);
        if (g_sat.cfg.face) face_voice_set_mic_level(g_sat.cfg.face, silent ? 0.f : sat_level_from_rms(sat_rms16(buf, got), -58.f, 40.f));
        if (!g_sat.streaming) continue;
        pthread_mutex_lock(&g_sat.rmu);
        bool speaking = g_sat.remote_active;
        pthread_mutex_unlock(&g_sat.rmu);
        bool muted = g_sat.cfg.mute_mic_while_speaking && (speaking || sat_now_ms() < g_sat.mute_until_ms);   // not while ringing: the wake word dismisses
        if (muted) memset(buf, 0, (size_t)got * 2);   // keep the stream (and HA's ping timer) alive
        int end_listen = sat_vad_filter(buf, got);  // zeros the chunk until the user starts talking
        char d[96];                             // no cJSON / heap per chunk (15 chunks a second)
        snprintf(d, sizeof(d), "{\"rate\":%d,\"width\":2,\"channels\":1,\"timestamp\":%lld}", ORVO_MIC_RATE,
                 (long long)(sent * 1000 / ORVO_MIC_RATE));
        int64_t t0 = sat_now_ms();
        sat_send_raw("audio-chunk", d, buf, (uint32_t)got * 2);
        if (end_listen) sat_send_event("audio-stop", NULL, NULL, 0);
        int64_t dt = sat_now_ms() - t0;
        // HA hangs up when it hears nothing for 5 s: make a stalled network path visible in the log
        if (dt > 1000) sat_log("mic chunk took %lld ms to send (network stalled)", (long long)dt);
        sent += got;
    }
    return NULL;
}

void *sat_spk_thread(void *arg)
{
    (void)arg;
    int16_t blk[SPK_BLOCK];
    bool open = false;
    int64_t idle_since = 0;
    for (;;) {
        pthread_mutex_lock(&g_sat.rmu);
        if (g_sat.count == 0 && !g_sat.remote_stop_pending) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 50 * 1000000L;
            if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&g_sat.r_data, &g_sat.rmu, &ts);
        }
        if (g_sat.count > 0) {
            int k = g_sat.count < SPK_BLOCK ? g_sat.count : SPK_BLOCK;
            for (int i = 0; i < k; i++) blk[i] = g_sat.ring[(g_sat.head + i) % g_sat.cap];
            g_sat.head = (g_sat.head + k) % g_sat.cap;
            g_sat.count -= k;
            bool remote = g_sat.remote_active;
            pthread_cond_broadcast(&g_sat.r_space);
            pthread_mutex_unlock(&g_sat.rmu);
            if (!open) { if (g_sat.cfg.audio.spk_begin) g_sat.cfg.audio.spk_begin(g_sat.cfg.audio.ctx); open = true; }
            if (remote && g_sat.cfg.face) face_voice_set_talk_level(g_sat.cfg.face, sat_level_from_rms(sat_rms16(blk, k), -46.f, 32.f));
            if (g_sat.cfg.audio.spk_write) g_sat.cfg.audio.spk_write(blk, k, g_sat.cfg.audio.ctx);
            idle_since = 0;
            continue;
        }
        if (g_sat.remote_stop_pending) {           // ring drained after HA's audio-stop
            g_sat.remote_stop_pending = false;
            g_sat.remote_active = false;
            g_sat.drop_reply = false;          // only that one reply was dropped
            pthread_mutex_unlock(&g_sat.rmu);
            if (open && g_sat.cfg.audio.spk_end) g_sat.cfg.audio.spk_end(g_sat.cfg.audio.ctx);
            open = false;
            if (g_sat.cfg.face) face_voice_set_talk_level(g_sat.cfg.face, 0.f);
            g_sat.mute_until_ms = sat_now_ms() + MUTE_TAIL_MS;
            sat_log("-> played");
            sat_send_event("played", NULL, NULL, 0);
            sat_post(FV_EV_TTS_END, NULL);
            continue;
        }
        bool reply = g_sat.remote_active;      // HA reply still streaming (gap between sentences)
        pthread_mutex_unlock(&g_sat.rmu);
        // close the speaker after local sounds; during a streamed reply keep it open across the
        // gaps between sentences (re-opening toggles mute + the amp: clicks / "stutter")
        if (open && !reply) {
            int64_t n = sat_now_ms();
            if (!idle_since) idle_since = n;
            else if (n - idle_since > 400) {
                if (g_sat.cfg.audio.spk_end) g_sat.cfg.audio.spk_end(g_sat.cfg.audio.ctx);
                open = false;
            }
        }
    }
    return NULL;
}

