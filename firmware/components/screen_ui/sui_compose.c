// sui_compose.c -- puts one frame together: the shown mode (or a slide between two modes),
// then the overlays (mode toast, photo controls, quick menu). Shared by firmware and simulator.
#include "screen_ui.h"
#include <string.h>
#include "sui_style.h"


static uint32_t cal_key(const sui_mgr_t *m, const sui_ctx_t *c)
{
    struct tm tm;
    localtime_r(&c->now, &tm);
    uint32_t k = (uint32_t)(tm.tm_yday * 1440 + tm.tm_hour * 60 + tm.tm_min);
    k = k * 31u + c->cal_version;
    k = k * 31u + (m->ovr && m->ovr_pinned ? 1u : 0u);
    k = k * 31u + (m->cfg.h24 ? 1u : 0u) + m->cfg.cal_days * 7u;
    return k | 1u;
}

static void draw_calendar(sui_mgr_t *m, sui_ctx_t *c)
{
    sui_gfx_t g;
    sui_gfx_init(&g, c->cal_frame, c->tmp);
    if (c->backdrop) sui_frame_copy(c->cal_frame, c->backdrop);
    else sui_view_backdrop(&g, 0.f);
    sui_cal_opts_t o = {.h24 = m->cfg.h24, .pinned = m->ovr && m->ovr_pinned && m->ovr_mode == SUI_MODE_CALENDAR,
                        .days = m->cfg.cal_days, .enter = clamp01(c->cal_enter)};
    sui_view_calendar(&g, c->cal, c->now, &o);
}

static uint32_t music_key(const sui_mgr_t *m, const sui_ctx_t *c)
{
    const sui_music_t *mu = c->music;
    uint32_t k = mu->version * 2654435761u;
    k = k * 31u + mu->art_version;
    k = k * 31u + (mu->playing ? 1u : 0u) + (mu->active ? 2u : 0u) + (mu->connected ? 4u : 0u) + (mu->book ? 8u : 0u);
    k = k * 31u + mu->volume + (mu->muted ? 101u : 0u) + (m->mus_volume << 8);
    k = k * 31u + (uint32_t)(m->mus_press + 2) + (m->mus_press >= 0 ? (uint32_t)(m->mus_press_t * 30.f) << 4 : 0u);
    return k | 1u;
}

static const uint16_t *music_frame(sui_mgr_t *m, sui_ctx_t *c, bool *dirty)
{
    const sui_music_t *mu = c->music;
    sui_gfx_t g;
    bool full = false;
    uint32_t av = mu->art ? mu->art_version * 2u + 1u : 2u;     // never 0
    if (av != c->music_art_ver) {
        sui_gfx_init(&g, c->music_bg, c->tmp);
        sui_music_backdrop(&g, mu->art);
        c->music_art_ver = av;
        c->music_key = 0;
    }
    sui_music_opts_t o = {.enter = clamp01(c->music_enter), .t = c->music_t, .press = m->mus_press, .press_t = m->mus_press_t,
                          .addr = c->addr};
    uint32_t k = music_key(m, c);
    if (k != c->music_key || c->music_enter < 1.f) {
        sui_frame_copy(c->music_static, c->music_bg);
        sui_gfx_init(&g, c->music_static, c->tmp);
        sui_view_music(&g, mu, &o);
        c->music_key = c->music_enter < 1.f ? 0 : k;
        full = true;
    }
    // live layer ~15 fps while playing (equaliser), else whenever the shown second changes
    uint32_t lk = (mu->pos_ms / 1000u) * 977u + (mu->playing ? (uint32_t)(c->music_t * 15.f) : 0u) + mu->dur_ms;
    if (full || lk != c->music_live_key) {
        if (full) sui_frame_copy(c->music_frame, c->music_static);
        else {
            int r[2][4];
            sui_music_live_rects(r);
            for (int i = 0; i < 2; i++) sui_frame_copy_rect(c->music_frame, c->music_static, r[i][0], r[i][1], r[i][2], r[i][3]);
        }
        sui_gfx_init(&g, c->music_frame, c->tmp);
        sui_view_music_live(&g, mu, &o);
        c->music_live_key = lk;
        *dirty = true;
    }
    return c->music_frame;
}

// Settings: static layer (redrawn when its key changes) + a live layer (spinners, caret)
static const uint16_t *settings_frame(sui_mgr_t *m, sui_ctx_t *c, bool *dirty)
{
    sui_gfx_t g;
    bool full = false;
    uint32_t k = sui_settings_key(m, c->wifi);
    if (k != c->set_key || c->set_enter < 1.f) {
        if (c->backdrop) sui_frame_copy(c->set_static, c->backdrop);
        else { sui_gfx_init(&g, c->set_static, c->tmp); sui_view_backdrop(&g, 0.f); }
        sui_gfx_init(&g, c->set_static, c->tmp);
        sui_view_settings(&g, m, c->wifi, clamp01(c->set_enter), c->set_t);
        c->set_key = c->set_enter < 1.f ? 0 : k;
        full = true;
    }
    int r[4][4];
    int n = sui_settings_live_rects(m, c->wifi, r);
    // live layer ~20 fps while something animates
    uint32_t lk = n ? (uint32_t)(c->set_t * 20.f) * 7u + (uint32_t)n : 0u;
    if (full || lk != c->set_live_key) {
        if (full) sui_frame_copy(c->set_frame, c->set_static);
        else for (int i = 0; i < n; i++) sui_frame_copy_rect(c->set_frame, c->set_static, r[i][0], r[i][1], r[i][2], r[i][3]);
        sui_gfx_init(&g, c->set_frame, c->tmp);
        if (n) sui_view_settings_live(&g, m, c->wifi, c->set_t);
        c->set_live_key = lk;
        *dirty = true;
    }
    return c->set_frame;
}

// renders mode `md` into its frame and returns it
static const uint16_t *mode_frame(sui_mgr_t *m, sui_ctx_t *c, sui_mode_t md, bool *dirty)
{
    switch (md) {
    case SUI_MODE_PHOTOS: {
        sui_gfx_t g;
        sui_gfx_init(&g, c->photo_frame, c->tmp);
        bool have = c->show && sui_show_draw(c->show, c->photo_frame, m->cfg.kenburns, m->cfg.photo_s);
        if (!have) {
            if (c->backdrop) sui_frame_copy(c->photo_frame, c->backdrop);
            else sui_view_backdrop(&g, 0.f);
            if (!c->show || c->show->n <= 0) sui_view_photo_empty(&g, c->addr, c->photos_enter);
        } else {
            if (m->cfg.photo_clock && c->now > 1600000000 && m->ctrl_t < 0.f && !m->menu) sui_view_photo_clock(&g, c->now, m->cfg.h24, clamp01(c->photos_enter * 1.5f - 0.3f));
            if (m->paused) sui_view_paused_badge(&g, 1.f);
        }
        *dirty = true;
        return c->photo_frame;
    }
    case SUI_MODE_CALENDAR: {
        uint32_t k = cal_key(m, c);
        if (k != c->cal_key || c->cal_enter < 1.f) {
            draw_calendar(m, c);
            c->cal_key = c->cal_enter < 1.f ? 0 : k;
            *dirty = true;
        }
        return c->cal_frame;
    }
    case SUI_MODE_MUSIC:
        if (c->music && c->music_frame && c->music_static && c->music_bg) return music_frame(m, c, dirty);
        return c->face;
    case SUI_MODE_SETTINGS:
        if (c->set_frame && c->set_static) return settings_frame(m, c, dirty);
        return c->face;
    default:
        return c->face;
    }
}

const uint16_t *sui_compose(sui_mgr_t *m, sui_ctx_t *c, float dt, bool face_changed, bool *changed)
{
    // entrance animations restart whenever a mode comes on screen
    if (m->shown != c->last_shown) {
        if (m->shown == SUI_MODE_CALENDAR) { c->cal_enter = 0.f; c->cal_key = 0; }
        if (m->shown == SUI_MODE_PHOTOS) c->photos_enter = 0.f;
        if (m->shown == SUI_MODE_MUSIC) { c->music_enter = 0.f; c->music_key = 0; }
        if (m->shown == SUI_MODE_SETTINGS) { c->set_enter = 0.f; c->set_key = 0; }
        c->last_shown = m->shown;
    }
    float tr = sui_mgr_tr_ease(m);
    // let the incoming page settle before its contents animate in
    if (m->shown == SUI_MODE_CALENDAR && (!m->in_tr || tr > 0.55f)) c->cal_enter += dt / 0.9f;
    if (m->shown == SUI_MODE_PHOTOS && (!m->in_tr || tr > 0.55f)) c->photos_enter += dt / 0.9f;
    if (m->shown == SUI_MODE_MUSIC && (!m->in_tr || tr > 0.55f)) c->music_enter += dt / 0.9f;
    if (c->music_enter > 1.f) c->music_enter = 1.f;
    if (m->shown == SUI_MODE_SETTINGS && (!m->in_tr || tr > 0.55f)) c->set_enter += dt / 0.8f;
    if (c->set_enter > 1.f) c->set_enter = 1.f;
    c->set_t += dt;
    if (c->set_t > 3600.f) c->set_t -= 3600.f;
    c->music_t += dt;
    if (c->music_t > 3600.f) c->music_t -= 3600.f;
    if (c->cal_enter > 1.f) c->cal_enter = 1.f;
    if (c->photos_enter > 1.f) c->photos_enter = 1.f;

    bool dirty = false;
    const uint16_t *base;
    float wa = 0.f;                                 // the weather card covers everything but Settings
    const uint16_t *wx = m->shown == SUI_MODE_SETTINGS ? NULL : sui_wx_frame(c->wx, c->tmp, c->now, m->cfg.h24, &wa, &dirty);
    bool face_involved = m->shown == SUI_MODE_FACE || (m->in_tr && m->from == SUI_MODE_FACE);
    if (wx && wa >= 1.f) {
        base = wx;                                  // opaque: the mode underneath isn't drawn at all
    } else if (m->in_tr && m->from != m->shown) {
        const uint16_t *a = mode_frame(m, c, m->from, &dirty);
        const uint16_t *b = mode_frame(m, c, m->shown, &dirty);
        sui_frame_slide(c->out, a, b, tr, m->tr_dir);
        base = c->out;
        dirty = true;
    } else {
        base = mode_frame(m, c, m->shown, &dirty);
    }
    if (face_involved && face_changed && !(wx && wa >= 1.f)) dirty = true;
    if (wx && wa < 1.f) {                           // fading in / out
        sui_frame_blend(c->out, base, wx, (int)(wa * 255));
        base = c->out;
    }

    bool toast = m->toast_t >= 0.f && m->toast_t <= 2.2f;
    bool ctrl = m->shown == SUI_MODE_PHOTOS && m->ctrl_t >= 0.f;
    bool menu = m->menu;
    bool overlay = toast || ctrl || menu;
    if (overlay) {
        if (base != c->out) sui_frame_copy(c->out, base);
        sui_gfx_t g;
        sui_gfx_init(&g, c->out, c->tmp);
        if (ctrl) {
            float a = m->ctrl_t < 0.25f ? m->ctrl_t / 0.25f : (m->ctrl_t > 4.0f ? 1.f - (m->ctrl_t - 4.0f) / 0.5f : 1.f);
            sui_view_photo_controls(&g, m->paused, c->show ? c->show->pos : 0, c->show ? c->show->n : 0, clamp01(a));
        }
        if (toast && !menu) sui_view_toast(&g, m->toast_mode, m->ovr && m->ovr_pinned, m->toast_t, m->mus_active);
        if (menu) sui_view_menu(&g, m, clamp01(m->menu_t / 0.35f));
        base = c->out;
        dirty = true;
    } else if (c->last_overlay) {
        dirty = true;                                   // an overlay just went away
    }
    c->last_overlay = overlay;
    // microphone muted / privacy / quiet mode: a pill on every screen (Settings shows it in its own way;
    // the face shows quiet mode on its own speaker button, so a quiet-only face needs no pill or frame copy)
    uint32_t tk = sui_timer_key(c->timer, m->shown);
    if (tk != c->timer_key) dirty = true;           // the countdown ticked / the card came or went
    bool micp = m->cfg.mic_off || m->cfg.privacy, qp = m->cfg.quiet && m->shown != SUI_MODE_FACE;
    bool mic = (micp || qp) && m->shown != SUI_MODE_SETTINGS && !m->in_tr;
    if (mic) {
        if (dirty || !c->last_mic) {                 // else c->out still holds last frame + badge
            if (base != c->out) sui_frame_copy(c->out, base);
            sui_gfx_t g;
            sui_gfx_init(&g, c->out, c->tmp);
            sui_view_mic_badge(&g, m->cfg.mic_off, m->cfg.privacy, m->cfg.quiet, 1.f);
            dirty = true;
        }
        base = c->out;
    } else if (c->last_mic) {
        dirty = true;
    }
    c->last_mic = mic;
    if (tk) {                                       // timers: on top of everything
        if (dirty) {
            if (base != c->out) sui_frame_copy(c->out, base);
            sui_gfx_t g;
            sui_gfx_init(&g, c->out, c->tmp);
            sui_timer_draw(&g, c->timer, m->shown);
        }
        base = c->out;
    }
    c->timer_key = tk;
    *changed = dirty;
    return base;
}
