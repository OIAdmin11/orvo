// sui_show.c -- slideshow timing: order/shuffle, preloading the next photo, crossfades, Ken Burns.
#include "screen_ui.h"
#include <math.h>
#include <string.h>

#define XFADE_S 1.2f

static uint32_t rnd(sui_show_t *s) { s->rng ^= s->rng << 13; s->rng ^= s->rng >> 17; s->rng ^= s->rng << 5; return s->rng; }

void sui_show_init(sui_show_t *s, sui_img_t *a, sui_img_t *b, uint32_t seed)
{
    memset(s, 0, sizeof(*s));
    s->cur = a; s->nxt = b;
    a->idx = b->idx = -1; a->ok = b->ok = false;
    s->rng = seed ? seed : 0x2545F491u;
    s->want = -1;
    s->xf = -1.f;
}

void sui_show_reset(sui_show_t *s, int n, bool shuffle)
{
    if (n > SUI_SHOW_MAX) n = SUI_SHOW_MAX;
    if (n < 0) n = 0;
    s->n = n;
    s->shuffle = shuffle;
    for (int i = 0; i < n; i++) s->order[i] = i;
    if (shuffle)
        for (int i = n - 1; i > 0; i--) { int j = (int)(rnd(s) % (uint32_t)(i + 1)); int t = s->order[i]; s->order[i] = s->order[j]; s->order[j] = t; }
    s->pos = 0;
    // a photo index on screen may no longer exist: drop both slots
    if (s->cur->idx >= n) s->cur->ok = false;
    if (s->nxt->idx >= n) s->nxt->ok = false;
    s->cur->idx = s->cur->ok ? s->cur->idx : -1;
    s->xf = -1.f;
    s->tpos = 0;
    s->want = n ? s->order[0] : -1;
    s->skip_now = false;
    if (s->cur->ok && n) {                            // keep showing it; continue after it
        for (int i = 0; i < n; i++) if (s->order[i] == s->cur->idx) { s->pos = i; break; }
        s->tpos = (s->pos + 1) % n;
        s->want = n > 1 ? s->order[s->tpos] : -1;
    }
}

void sui_show_skip(sui_show_t *s, int dir) { s->jump = dir; }

int sui_show_current(const sui_show_t *s) { return s->cur->ok ? s->cur->idx : -1; }

static void swap_slots(sui_show_t *s)
{
    sui_img_t *t = s->cur; s->cur = s->nxt; s->nxt = t;
    s->t = s->xf >= 0.f ? s->t_nxt : 0.f;
    s->kb_cur = s->kb_nxt;
    s->xf = -1.f;
}

void sui_show_tick(sui_show_t *s, float dt, bool active, bool paused, float photo_s)
{
    if (s->n <= 0) { s->want = -1; return; }
    if (photo_s < 3.f) photo_s = 3.f;
    int n = s->n;
    if (!s->cur->ok) {                                   // first photo: show it as soon as it's decoded
        s->tpos = s->pos % n;
        s->want = s->order[s->tpos];
        if (s->nxt->ok && s->nxt->idx == s->want) {
            s->xf = -1.f;
            swap_slots(s);
            s->t = 0.f;
            s->tpos = (s->pos + 1) % n;
            s->want = n > 1 ? s->order[s->tpos] : -1;
        }
        return;
    }
    if (s->jump) {
        if (s->xf >= 0.f) { swap_slots(s); s->pos = s->tpos; }        // finish a running fade first
        s->tpos = ((s->pos + s->jump) % n + n) % n;
        s->jump = 0;
        if (s->order[s->tpos] == s->cur->idx) s->tpos = (s->pos + 1) % n;
        s->skip_now = n > 1;
    }
    if (n > 1 && s->want < 0) s->tpos = (s->pos + 1) % n;
    s->want = n > 1 ? s->order[s->tpos] : -1;
    if (!active) return;
    if (s->xf >= 0.f) {
        s->xf += dt / XFADE_S;
        s->t += dt;
        s->t_nxt += dt;
        if (s->xf >= 1.f) {
            swap_slots(s);
            s->pos = s->tpos;
            s->tpos = (s->pos + 1) % n;
            s->want = n > 1 ? s->order[s->tpos] : -1;
        }
        return;
    }
    if (!paused) s->t += dt;
    bool ready = s->want >= 0 && s->nxt->ok && s->nxt->idx == s->want;
    if (ready && (s->skip_now || (!paused && s->t >= photo_s))) {
        s->skip_now = false;
        s->xf = 0.f;
        s->t_nxt = 0.f;
        s->kb_nxt = (int)(rnd(s) % 4);
    }
}

static void kb_offset(int variant, float t, float photo_s, bool kb, int *ox, int *oy)
{
    const int RX = SUI_PHOTO_W - SUI_W, RY = SUI_PHOTO_H - SUI_H;
    if (!kb) { *ox = RX / 2; *oy = RY / 2; return; }
    float p = t / (photo_s + 1.2f);
    if (p > 1.f) p = 1.f;
    p = p * p * (3.f - 2.f * p) * 0.85f + p * 0.15f;     // ease in-out, never fully stops
    static const float a[4][4] = {{0, 0, 1, 1}, {1, 0, 0, 1}, {0, 1, 1, 0}, {1, 1, 0, 0}};
    *ox = (int)lroundf((a[variant & 3][0] + (a[variant & 3][2] - a[variant & 3][0]) * p) * RX);
    *oy = (int)lroundf((a[variant & 3][1] + (a[variant & 3][3] - a[variant & 3][1]) * p) * RY);
}

bool sui_show_draw(const sui_show_t *s, uint16_t *dst, bool kenburns, float photo_s)
{
    if (!s->cur->ok || !s->cur->px) return false;
    int ox, oy;
    kb_offset(s->kb_cur, s->t, photo_s, kenburns, &ox, &oy);
    sui_frame_crop(dst, s->cur->px, SUI_PHOTO_W, SUI_PHOTO_H, ox, oy);
    if (s->xf >= 0.f && s->nxt->ok && s->nxt->px) {
        float e = s->xf * s->xf * (3.f - 2.f * s->xf);
        kb_offset(s->kb_nxt, s->t_nxt, photo_s, kenburns, &ox, &oy);
        sui_frame_crop_blend(dst, s->nxt->px, SUI_PHOTO_W, SUI_PHOTO_H, ox, oy, (int)(e * 255));
    }
    return true;
}
