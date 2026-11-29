// face_anim.c -- face animator: expression state machine, timing, glances and per-frame primitive build.
#include "face_anim_priv.h"

#define C_SEAFOAM RGB565(0x8F, 0xCF, 0xB8)

#define OUT_DUR 0.16f

static const char *k_names[EXPR_COUNT] = {"happy", "fierce", "sleepy", "talking", "drinking", "thinking",
                                              "listening", "confused"};
const char *face_expr_name(face_expr_t e) { return (e >= 0 && e < EXPR_COUNT) ? k_names[e] : "?"; }

static uint32_t rng_next(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}
static float frand(uint32_t *s, float lo, float hi) { return lo + (hi - lo) * ((rng_next(s) >> 8) * (1.f / 16777216.f)); }

/* ------------------------------------------------------------------ state machine */
static void reset_expr_events(face_anim_t *a)
{
    float n = a->now;
    a->happy_pulse_next = n + frand(&a->rng, 1.2f, 2.6f); a->happy_pulse_t0 = -100.f;
    a->fierce_shake_next = n + frand(&a->rng, 0.6f, 1.4f); a->fierce_shake_t0 = -100.f;
    a->sleepy_nod_next = n + frand(&a->rng, 2.5f, 4.5f); a->sleepy_nod_t0 = -100.f;
    a->talk_m = 0.f; a->talk_v = 0.f; a->talk_target = 0.f; a->talk_next = n + 0.3f;
    a->talk_pause_until = 0.f; a->talk_word_end = n + frand(&a->rng, 0.6f, 1.5f);
    a->think_glance_next = n + 0.5f; a->think_twitch_next = n + frand(&a->rng, 0.9f, 2.0f); a->think_twitch_t0 = -100.f;
    a->think_tx = a->think_ty = 0.f;
    a->confused_shake_t0 = n + 0.05f; a->confused_shake_next = n + frand(&a->rng, 2.4f, 3.6f);
    a->listen_pop_t0 = -100.f;
}

void face_anim_init(face_anim_t *a, face_expr_t first, uint32_t seed)
{
    memset(a, 0, sizeof(*a));
    a->rng = seed ? seed : 0x1234567u;
    a->cur = a->next = first;
    a->phase = PHASE_IN;
    a->talk_level_ext = -1.f;
    a->blink_next = 1.5f; a->blink_t0 = -100.f;
    reset_expr_events(a);
}

void face_anim_go(face_anim_t *a, face_expr_t e)
{
    if (e < 0 || e >= EXPR_COUNT) return;
    if (a->phase == PHASE_OUT) { a->next = e; return; }
    if (e == a->cur) {                 // already showing it: no re-transition, just a little accent
        if (e == EXPR_LISTENING) a->listen_pop_t0 = a->now;
        if (e == EXPR_CONFUSED) a->confused_shake_t0 = a->now;
        if (e == EXPR_HAPPY) a->happy_pulse_t0 = a->now;
        return;
    }
    float o = (a->phase == PHASE_IN) ? intro_open(a->cur, a->t) : 1.f;
    a->out_from = clamp01(o);
    a->next = e;
    a->phase = PHASE_OUT;
    a->phase_t = 0.f;
}

face_expr_t face_anim_target(const face_anim_t *a) { return a->phase == PHASE_OUT ? a->next : a->cur; }

void face_anim_set_talk_level(face_anim_t *a, float level) { a->talk_level_ext = level; }
void face_anim_set_listen_level(face_anim_t *a, float level) { a->listen_level_ext = clamp01(level); }

static const float k_glance[][2] = {{0, 0}, {14, -8}, {-12, -10}, {10, 6}, {-8, 4}, {18, -14}, {-16, -4}};

// mouth for the talking face: follows the audio level, else (babble) random "words"
static void talk_update(face_anim_t *a, float dt)
{
    float n = a->now;
    if (a->talk_level_ext >= 0.f) {
        a->talk_target = clamp01(a->talk_level_ext);
    } else if (n >= a->talk_next) {
        if (n >= a->talk_word_end) {            // pause between "words"
            a->talk_pause_until = n + frand(&a->rng, 0.15f, 0.45f);
            a->talk_word_end = a->talk_pause_until + frand(&a->rng, 0.5f, 1.6f);
        }
        if (n < a->talk_pause_until) {
            a->talk_target = 0.f;
            a->talk_next = a->talk_pause_until;
        } else {
            float r = frand(&a->rng, 0, 1);
            a->talk_target = r < 0.2f ? 0.f : (r < 0.65f ? frand(&a->rng, 0.35f, 0.6f) : frand(&a->rng, 0.75f, 1.f));
            a->talk_next = n + frand(&a->rng, 0.07f, 0.17f);
        }
    }
    // critically-damped-ish spring, substepped
    const float K = 900.f, D = 2.f * 30.f * 0.85f;
    float h = dt / 4.f;
    for (int i = 0; i < 4; i++) {
        a->talk_v += ((a->talk_target - a->talk_m) * K - D * a->talk_v) * h;
        a->talk_m += a->talk_v * h;
    }
    if (a->talk_m < 0.f) { a->talk_m = 0.f; a->talk_v = 0.f; }
    if (a->talk_m > 1.1f) a->talk_m = 1.1f;
}

void face_anim_update(face_anim_t *a, float dt)
{
    if (dt > 0.1f) dt = 0.1f;
    a->now += dt; a->t += dt; a->phase_t += dt;
    if (a->phase == PHASE_OUT && a->phase_t >= OUT_DUR) {
        a->cur = a->next;
        a->phase = PHASE_IN;
        a->phase_t = 0.f;
        a->t = 0.f;
        reset_expr_events(a);
    } else if (a->phase == PHASE_IN && a->t > 1.2f) {
        a->phase = PHASE_HOLD;
    }
    float n = a->now;
    // blinks
    if (n >= a->blink_next) {
        a->blink_t0 = n;
        a->blink_double = frand(&a->rng, 0, 1) < 0.18f;
        a->blink_next = n + frand(&a->rng, 2.2f, 5.5f);
    }
    switch (a->cur) {
    case EXPR_HAPPY:
        if (n >= a->happy_pulse_next) { a->happy_pulse_t0 = n; a->happy_pulse_next = n + frand(&a->rng, 2.5f, 4.5f); }
        break;
    case EXPR_FIERCE:
        if (n >= a->fierce_shake_next) { a->fierce_shake_t0 = n; a->fierce_shake_next = n + frand(&a->rng, 1.5f, 3.0f); }
        break;
    case EXPR_SLEEPY:
        if (n >= a->sleepy_nod_next) { a->sleepy_nod_t0 = n; a->sleepy_nod_next = n + frand(&a->rng, 6.f, 9.f); }
        break;
    case EXPR_TALKING: talk_update(a, dt); break;
    case EXPR_LISTENING: {
        float k = 1.f - expf(-(a->listen_level_ext > a->listen_m ? 25.f : 6.f) * dt);   // fast attack, slow release
        a->listen_m += (a->listen_level_ext - a->listen_m) * k;
        break;
    }
    case EXPR_CONFUSED:
        if (n >= a->confused_shake_next) { a->confused_shake_t0 = n; a->confused_shake_next = n + frand(&a->rng, 2.6f, 4.0f); }
        break;
    case EXPR_THINKING: {
        if (n >= a->think_glance_next) {
            int i = (int)frand(&a->rng, 0.f, 6.999f);
            a->think_tx = k_glance[i][0]; a->think_ty = k_glance[i][1];
            a->think_glance_next = n + frand(&a->rng, 0.7f, 1.8f);
        }
        if (n >= a->think_twitch_next) { a->think_twitch_t0 = n; a->think_twitch_next = n + frand(&a->rng, 1.2f, 3.0f); }
        float k = 1.f - expf(-9.f * dt);
        a->think_gx += (a->think_tx - a->think_gx) * k;
        a->think_gy += (a->think_ty - a->think_gy) * k;
        break;
    }
    default:
        break;
    }
}

void face_anim_build(const face_anim_t *a, face_scene_t *s)
{
    s->count = 0;
    s->bg = C_SEAFOAM;
    bool outro = a->phase == PHASE_OUT;
    float o = outro ? a->out_from * (1.f - ease_in_out(a->phase_t / OUT_DUR)) : intro_open(a->cur, a->t);
    float t = a->t;
    switch (a->cur) {
    case EXPR_HAPPY: build_happy(a, s, t, o); break;
    case EXPR_FIERCE: build_fierce(a, s, t, o); break;
    case EXPR_SLEEPY: build_sleepy(a, s, t, o); break;
    case EXPR_TALKING: build_talking(a, s, t, o); break;
    case EXPR_DRINKING: build_drinking(a, s, t, o, outro); break;
    case EXPR_THINKING: build_thinking(a, s, t, o, outro); break;
    case EXPR_LISTENING: build_listening(a, s, t, o); break;
    case EXPR_CONFUSED: build_confused(a, s, t, o); break;
    default: break;
    }
    face_hud_build(a, s);
}
