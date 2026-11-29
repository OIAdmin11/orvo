// face_sched.c -- random expression scheduler with manual override.
#include "face_core.h"

static uint32_t xs(uint32_t *s)
{
    uint32_t x = *s ? *s : 0xA5A5A5A5u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

static float dwell_s(face_sched_t *s)
{
    uint32_t lo = s->dwell_min_ms, hi = s->dwell_max_ms;
    if (hi < lo) hi = lo;
    uint32_t ms = lo + (hi > lo ? xs(&s->rng) % (hi - lo + 1) : 0);
    return ms / 1000.f;
}

void face_sched_init(face_sched_t *s, face_expr_t cur, uint32_t dwell_min_ms, uint32_t dwell_max_ms, uint32_t seed)
{
    s->rng = seed ? seed : 0xC0FFEEu;
    s->dwell_min_ms = dwell_min_ms;
    s->dwell_max_ms = dwell_max_ms;
    s->now = 0.f;
    s->paused = false;
    s->cur = cur;
    s->next_switch = dwell_s(s);
}

bool face_sched_tick(face_sched_t *s, float dt, face_expr_t *out)
{
    s->now += dt;
    if (s->cur >= EXPR_IDLE_COUNT) s->cur = EXPR_HAPPY;
    if (s->paused || s->now < s->next_switch) return false;
    face_expr_t e = (face_expr_t)(xs(&s->rng) % (EXPR_IDLE_COUNT - 1));
    if (e >= s->cur) e = (face_expr_t)(e + 1);            // never repeat
    s->cur = e;
    s->next_switch = s->now + dwell_s(s);
    if (out) *out = e;
    return true;
}

face_expr_t face_sched_next(face_sched_t *s)
{
    s->cur = (face_expr_t)((s->cur + 1) % EXPR_IDLE_COUNT);
    s->next_switch = s->now + dwell_s(s);
    return s->cur;
}

void face_sched_jump(face_sched_t *s, face_expr_t e)
{
    s->cur = e;
    s->next_switch = s->now + dwell_s(s);
}
