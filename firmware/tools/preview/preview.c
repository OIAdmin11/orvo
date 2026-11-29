// Desktop preview: runs the exact firmware face_core code (animator + scheduler +
// dirty-rect rasterizer) and writes raw RGB24 frames to stdout for ffmpeg.
//
//   preview clip <expr> <seconds> [fps]   intro -> idle loop -> outro of one expression
//   preview demo <seconds_each> [fps]     cycles all six in order (like pressing q)
//   preview random <seconds> [fps]        random scheduler (4-15 s dwell)
//   preview verify <seconds>              checks dirty-rect output == full redraw, prints timing
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "face_core.h"

static uint16_t fb[FACE_W * FACE_H], fb2[FACE_W * FACE_H];
static uint8_t scratch[FACE_W * FACE_H], scratch2[FACE_W * FACE_H];
static float rowcov[FACE_W + 2], rowcov2[FACE_W + 2];
static face_renderer_t R, R2;
static face_scene_t scene;
static uint8_t rgb[FACE_W * FACE_H * 3];

static void emit(void)
{
    for (int i = 0; i < FACE_W * FACE_H; i++) {
        uint16_t c = fb[i];
        int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
        rgb[i * 3 + 0] = (uint8_t)((r << 3) | (r >> 2));
        rgb[i * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
        rgb[i * 3 + 2] = (uint8_t)((b << 3) | (b >> 2));
    }
    fwrite(rgb, 1, sizeof(rgb), stdout);
}

static face_expr_t parse_expr(const char *s)
{
    for (int i = 0; i < EXPR_COUNT; i++)
        if (!strcmp(s, face_expr_name((face_expr_t)i))) return (face_expr_t)i;
    fprintf(stderr, "unknown expression %s\n", s);
    exit(2);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: see source\n"); return 2; }
    size_t pool_n = face_can_cache_bytes();
    void *pool = malloc(pool_n);
    double tc = now_ms();
    face_renderer_init(&R, fb, scratch, rowcov, pool, pool_n);
    fprintf(stderr, "can cache: %zu bytes, built in %.1f ms\n", pool_n, now_ms() - tc);
    face_anim_t A;
    const char *mode = argv[1];
    if (!strcmp(mode, "clip")) {
        face_expr_t e = parse_expr(argv[2]);
        float secs = (float)atof(argv[3]);
        int fps = argc > 4 ? atoi(argv[4]) : 30;
        float dt = 1.f / fps;
        face_anim_init(&A, e, 1234u + e * 77u);
        int frames = (int)(secs * fps), out_at = frames - (int)(0.2f * fps);
        for (int f = 0; f < frames; f++) {
            if (f == out_at) { A.out_from = 1.f; A.next = e; A.phase = PHASE_OUT; A.phase_t = 0.f; } // outro -> seamless loop
            if (e == EXPR_LISTENING) {   // fake mic: syllable bursts so the sound-wave ears react
                float tt = f * dt, env = 0.5f + 0.5f * sinf(6.2831853f * 3.1f * tt);
                float word = fmodf(tt, 2.2f) < 1.4f ? 1.f : 0.08f;
                face_anim_set_listen_level(&A, tt < 0.8f ? 0.05f : word * (0.35f + 0.6f * env));
            }
            if (f >= out_at && A.phase != PHASE_OUT) A.phase = PHASE_OUT, A.phase_t = 0.17f; // hold bar
            face_anim_build(&A, &scene);
            face_render(&R, &scene, NULL);
            emit();
            face_anim_update(&A, dt);
        }
    } else if (!strcmp(mode, "demo")) {
        float each = (float)atof(argv[2]);
        int fps = argc > 3 ? atoi(argv[3]) : 30;
        float dt = 1.f / fps;
        face_sched_t S;
        face_anim_init(&A, EXPR_HAPPY, 42u);
        face_sched_init(&S, EXPR_HAPPY, 4000, 15000, 7u);
        int per = (int)(each * fps);
        for (int f = 0; f < per * EXPR_IDLE_COUNT; f++) {
            if (f > 0 && f % per == 0) {
                face_expr_t e = face_sched_next(&S);     // same path as pressing 'q' / BOOT
                fprintf(stderr, "[%.2fs] q -> %s\n", f * dt, face_expr_name(e));
                face_anim_go(&A, e);
            }
            face_anim_build(&A, &scene);
            face_render(&R, &scene, NULL);
            emit();
            face_anim_update(&A, dt);
        }
    } else if (!strcmp(mode, "random")) {
        float secs = (float)atof(argv[2]);
        int fps = argc > 3 ? atoi(argv[3]) : 30;
        float dt = 1.f / fps;
        face_sched_t S;
        face_anim_init(&A, EXPR_HAPPY, 99u);
        face_sched_init(&S, EXPR_HAPPY, 4000, 15000, 3u);
        for (int f = 0; f < (int)(secs * fps); f++) {
            face_expr_t e;
            if (face_sched_tick(&S, dt, &e)) { fprintf(stderr, "[%.2fs] random -> %s\n", f * dt, face_expr_name(e)); face_anim_go(&A, e); }
            face_anim_build(&A, &scene);
            face_render(&R, &scene, NULL);
            emit();
            face_anim_update(&A, dt);
        }
    } else if (!strcmp(mode, "verify")) {
        float secs = (float)atof(argv[2]);
        face_renderer_init(&R2, fb2, scratch2, rowcov2, NULL, 0);  // no cache, full redraw each frame
        face_sched_t S;
        face_anim_init(&A, EXPR_HAPPY, 5u);
        face_sched_init(&S, EXPR_HAPPY, 1500, 3000, 11u);
        int frames = (int)(secs * 30), bad = 0;
        double t_inc = 0, worst = 0, t_full = 0;
        long dirty_px = 0;
        for (int f = 0; f < frames; f++) {
            face_expr_t e;
            if (face_sched_tick(&S, 1.f / 30, &e)) face_anim_go(&A, e);
            // the speaker / quiet-mode button flips every 7 s: its dirty rects must match a full redraw too
            face_anim_set_hud(&A, (f / 210) & 1 ? FACE_HUD_QUIET : FACE_HUD_SPEAKER, 46.f, 434.f, 26.f);
            face_anim_build(&A, &scene);
            double t0 = now_ms();
            face_render(&R, &scene, NULL);
            double t1 = now_ms();
            face_render_invalidate(&R2);
            face_render(&R2, &scene, NULL);
            double t2 = now_ms();
            if (t1 - t0 > 1.0) fprintf(stderr, "slow frame %d: %.2f ms expr=%s phase=%d t=%.2f dirty=%d rects=%d\n", f, t1 - t0, face_expr_name(A.cur), A.phase, A.t, R.last_dirty_px, R.last_rect_count);
            t_inc += t1 - t0; t_full += t2 - t1; if (t1 - t0 > worst) worst = t1 - t0;
            dirty_px += R.last_dirty_px;
            int diff = 0, maxd = 0;
            for (int i = 0; i < FACE_W * FACE_H; i++) {
                if (fb[i] != fb2[i]) {
                    int d = abs((fb[i] >> 11) - (fb2[i] >> 11)) + abs(((fb[i] >> 5) & 63) - ((fb2[i] >> 5) & 63)) / 2 + abs((fb[i] & 31) - (fb2[i] & 31));
                    if (d > maxd) maxd = d;
                    diff++;
                }
            }
            // the cached (pre-rotated) can differs from on-the-fly resampling by rounding only
            if (maxd > 3) { bad++; if (bad < 5) fprintf(stderr, "frame %d expr %s: %d px differ (max %d)\n", f, face_expr_name(A.cur), diff, maxd); }
            face_anim_update(&A, 1.f / 30);
        }
        fprintf(stderr, "verify: %d frames, %d bad; incremental avg %.2f ms (worst %.2f), full redraw avg %.2f ms, avg dirty %ld px\n",
                frames, bad, t_inc / frames, worst, t_full / frames, dirty_px / frames);
        return bad ? 1 : 0;
    }
    return 0;
}
