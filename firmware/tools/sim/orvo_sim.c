// orvo_sim -- the real Orvo firmware logic (orvo_sat Wyoming satellite + face_voice director
// + face_core renderer) running on Linux, so it can be tested end to end against a fake
// Home Assistant (tools/ha_emulator/fake_ha.py, which uses the real `wyoming` library).
//
//   orvo_sim [--port 10700] [--mic mic.wav] [--frames out.rgb] [--fps 15] [--duration 30]
//            [--spk-out played.wav] [--start happy] [--dwell-min 4000 --dwell-max 15000]
//
// mic.wav: 16 kHz mono 16-bit, streamed in real time from the moment HA starts the satellite.
// out.rgb: raw 400x240 RGB24 frames (half size) for the GIF renderer; first line of the
//          sidecar out.rgb.txt holds the wall-clock start time, then one line per frame.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "face_core.h"
#include "face_voice.h"
#include "orvo_sat.h"

static int16_t *g_mic;
static size_t g_mic_n, g_mic_pos;
static double g_mic_t0 = -1;
static int16_t *g_spk;
static size_t g_spk_n, g_spk_cap;
static pthread_mutex_t g_spk_mu = PTHREAD_MUTEX_INITIALIZER;
static double g_start;
static FILE *g_log;
static void out_log(const char *msg);
static double wall(void);
static double mono(void);

static double wall(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}
static double mono(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}
static void sleep_until(double t)
{
    double d = t - mono();
    if (d > 0) usleep((useconds_t)(d * 1e6));
}

static void out_log(const char *msg)
{
    printf("[%7.3f] %s\n", mono() - g_start, msg);
    fflush(stdout);
    if (g_log) { fprintf(g_log, "%.3f\t%s\n", wall(), msg); fflush(g_log); }
}
static void face_log(const char *msg, void *ctx) { (void)ctx; out_log(msg); }

static int16_t *load_wav(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(sz);
    if (fread(b, 1, sz, f) != (size_t)sz) { fprintf(stderr, "short read\n"); exit(1); }
    fclose(f);
    // find "data" chunk
    long p = 12;
    while (p + 8 <= sz) {
        uint32_t len = b[p + 4] | b[p + 5] << 8 | b[p + 6] << 16 | (uint32_t)b[p + 7] << 24;
        if (!memcmp(b + p, "fmt ", 4)) {
            int ch = b[p + 10] | b[p + 11] << 8, rate = b[p + 12] | b[p + 13] << 8 | b[p + 14] << 16;
            if (ch != 1 || rate != 16000) { fprintf(stderr, "%s must be 16 kHz mono\n", path); exit(1); }
        }
        if (!memcmp(b + p, "data", 4)) {
            if (p + 8 + (long)len > sz) len = (uint32_t)(sz - p - 8);
            int16_t *s = malloc(len);
            memcpy(s, b + p + 8, len);
            *n = len / 2;
            free(b);
            return s;
        }
        p += 8 + len + (len & 1);
    }
    fprintf(stderr, "%s: no data chunk\n", path);
    exit(1);
}

static void save_wav(const char *path, const int16_t *s, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint32_t dl = (uint32_t)(n * 2), rl = 36 + dl, rate = 16000, br = 32000, fl = 16;
    uint16_t pcm = 1, ch = 1, ba = 2, bps = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&rl, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fl, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&ba, 2, 1, f); fwrite(&bps, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&dl, 4, 1, f);
    fwrite(s, 2, n, f);
    fclose(f);
}

// --- audio interface: real-time paced like the I2S DMA on the device
static int sim_mic_read(int16_t *buf, int n, void *ctx)
{
    (void)ctx;
    if (g_mic_t0 < 0) g_mic_t0 = mono();
    static uint32_t rng = 12345;
    // the test "mic recording" starts when HA starts the satellite (so HA's audio clock == file clock)
    static bool started;
    if (!started && orvo_sat_streaming()) {
        started = true;
        g_mic_pos = 0;
        g_mic_t0 = mono();
        char m[96];
        snprintf(m, sizeof(m), "mic: test recording starts now (wall %.3f)", wall());
        out_log(m);
    }
    if (!started) {
        for (int i = 0; i < n; i++) buf[i] = 0;
        usleep(64000);
        return n;
    }
    for (int i = 0; i < n; i++) {
        rng = rng * 1664525u + 1013904223u;
        int16_t noise = (int16_t)((int32_t)(rng >> 16) % 40 - 20);   // ~ -64 dBFS room noise
        buf[i] = (g_mic && g_mic_pos < g_mic_n) ? g_mic[g_mic_pos] : noise;
        g_mic_pos++;
    }
    sleep_until(g_mic_t0 + (double)g_mic_pos / 16000.0);
    return n;
}

static double g_spk_t;
static int sim_spk_write(const int16_t *buf, int n, void *ctx)
{
    (void)ctx;
    pthread_mutex_lock(&g_spk_mu);
    if (g_spk_n + n > g_spk_cap) {
        g_spk_cap = (g_spk_n + n) * 2;
        g_spk = realloc(g_spk, g_spk_cap * 2);
    }
    memcpy(g_spk + g_spk_n, buf, (size_t)n * 2);
    g_spk_n += n;
    pthread_mutex_unlock(&g_spk_mu);
    double now = mono();
    if (g_spk_t < now) g_spk_t = now;
    g_spk_t += n / (double)ORVO_SPK_RATE;
    sleep_until(g_spk_t - 0.04);   // keep ~40 ms "DMA" queued
    return n;
}
static void sim_spk_begin(void *ctx) { (void)ctx; g_spk_t = 0; }
static void sim_spk_end(void *ctx) { (void)ctx; }

static volatile int g_stop;
static void on_sig(int s) { (void)s; g_stop = 1; }

static face_expr_t parse_expr(const char *s)
{
    for (int i = 0; i < EXPR_COUNT; i++)
        if (!strcmp(s, face_expr_name((face_expr_t)i))) return (face_expr_t)i;
    return EXPR_HAPPY;
}

int main(int argc, char **argv)
{
    int port = 10700, fps = 15;
    double duration = 30;
    const char *mic = NULL, *frames = NULL, *spk_out = NULL, *logpath = NULL;
    face_expr_t start = EXPR_HAPPY;
    int dmin = 4000, dmax = 15000;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--port")) port = atoi(v), i++;
        else if (!strcmp(a, "--mic")) mic = v, i++;
        else if (!strcmp(a, "--frames")) frames = v, i++;
        else if (!strcmp(a, "--fps")) fps = atoi(v), i++;
        else if (!strcmp(a, "--duration")) duration = atof(v), i++;
        else if (!strcmp(a, "--spk-out")) spk_out = v, i++;
        else if (!strcmp(a, "--log")) logpath = v, i++;
        else if (!strcmp(a, "--start")) start = parse_expr(v), i++;
        else if (!strcmp(a, "--dwell-min")) dmin = atoi(v), i++;
        else if (!strcmp(a, "--dwell-max")) dmax = atoi(v), i++;
        else { fprintf(stderr, "unknown arg %s\n", a); return 2; }
    }
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    signal(SIGPIPE, SIG_IGN);
    g_start = mono();
    if (logpath) g_log = fopen(logpath, "w");
    if (mic) g_mic = load_wav(mic, &g_mic_n);

    // face
    static face_renderer_t R;
    static face_anim_t A;
    static face_sched_t S;
    static face_scene_t scene;
    uint16_t *fb = calloc(FACE_W * FACE_H, 2);
    uint8_t *scratch = calloc(FACE_W * FACE_H, 1);
    float *rowcov = calloc(FACE_W + 8, sizeof(float));
    size_t pool_n = face_can_cache_bytes();
    void *pool = malloc(pool_n);
    face_renderer_init(&R, fb, scratch, rowcov, pool, pool_n);
    face_anim_init(&A, start, 99u);
    face_sched_init(&S, start, (uint32_t)dmin, (uint32_t)dmax, 1234u);
    face_voice_t *fv = face_voice_create(&g_face_voice_map, face_log, NULL);

    orvo_sat_cfg_t cfg;
    orvo_sat_default_cfg(&cfg);
    cfg.port = port;
    cfg.face = fv;
    cfg.log = out_log;
    cfg.audio = (orvo_audio_if_t){sim_mic_read, sim_spk_write, sim_spk_begin, sim_spk_end, NULL};
    if (orvo_sat_start(&cfg)) return 1;

    FILE *fo = frames ? fopen(frames, "wb") : NULL, *fs = NULL;
    if (frames) {
        char side[512];
        snprintf(side, sizeof(side), "%s.txt", frames);
        fs = fopen(side, "w");
        fprintf(fs, "start_wall %.3f fps %d w 400 h 240\n", wall(), fps);
    }
    uint8_t *small = malloc(400 * 240 * 3);
    const double render_dt = 1.0 / 30.0;
    double t_next = mono(), t_frame = 0, last = mono();
    long nframes = 0;
    face_expr_t last_logged = EXPR_COUNT;
    while (!g_stop && mono() - g_start < duration) {
        double now = mono();
        float dt = (float)(now - last);
        last = now;
        face_voice_update(fv, &A, &S, dt);
        face_expr_t e;
        if (!face_voice_busy(fv) && face_sched_tick(&S, dt, &e)) {
            char m[80];
            snprintf(m, sizeof(m), "expression -> %s (random)", face_expr_name(e));
            out_log(m);
            face_anim_go(&A, e);
        } else if (face_voice_busy(fv)) {
            face_sched_tick(&S, dt, NULL);   // scheduler clock keeps running but is paused
        }
        face_anim_update(&A, dt);
        face_anim_build(&A, &scene);
        face_render(&R, &scene, NULL);
        if (face_anim_target(&A) != last_logged) last_logged = face_anim_target(&A);
        if (fo && now - g_start >= t_frame) {
            for (int y = 0; y < 240; y++)
                for (int x = 0; x < 400; x++) {
                    int r = 0, g = 0, b = 0;
                    for (int k = 0; k < 4; k++) {
                        uint16_t p = fb[(y * 2 + (k >> 1)) * FACE_W + x * 2 + (k & 1)];
                        r += ((p >> 11) & 31) * 255 / 31; g += ((p >> 5) & 63) * 255 / 63; b += (p & 31) * 255 / 31;
                    }
                    uint8_t *o = small + (y * 400 + x) * 3;
                    o[0] = (uint8_t)(r / 4); o[1] = (uint8_t)(g / 4); o[2] = (uint8_t)(b / 4);
                }
            fwrite(small, 1, 400 * 240 * 3, fo);
            fprintf(fs, "%ld %.3f %s %s\n", nframes, wall(), face_expr_name(A.cur), face_voice_busy(fv) ? "voice" : "idle");
            nframes++;
            t_frame += 1.0 / fps;
        }
        t_next += render_dt;
        sleep_until(t_next);
        if (mono() > t_next + 0.5) t_next = mono();
    }
    if (fo) { fclose(fo); fclose(fs); }
    if (spk_out) {
        pthread_mutex_lock(&g_spk_mu);
        save_wav(spk_out, g_spk, g_spk_n);
        pthread_mutex_unlock(&g_spk_mu);
    }
    char m[120];
    snprintf(m, sizeof(m), "sim done: %ld frames, %.2f s of speaker audio", nframes, g_spk_n / (double)ORVO_SPK_RATE);
    out_log(m);
    return 0;
}
