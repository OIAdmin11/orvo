// sui_timer.c -- the voice-timer layer: countdown pill + "Time's up!" card (see sui_timer.h).
#include "screen_ui.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "sui_style.h"

#define CARD_W 460
#define CARD_H 280
#define CARD_X ((SUI_W - CARD_W) / 2)
#define CARD_Y ((SUI_H - CARD_H) / 2)
#define BTN_W 320
#define BTN_H 78
#define BTN_X ((SUI_W - BTN_W) / 2)
#define BTN_Y (CARD_Y + CARD_H - BTN_H - 26)

void sui_timer_fmt(int s, char *buf, size_t n)
{
    if (s < 0) s = 0;
    if (s >= 3600) snprintf(buf, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(buf, n, "%d:%02d", s / 60, s % 60);
}

static bool pill_shown(const sui_timer_t *t, int shown) { return t->count > 0 && shown != SUI_MODE_SETTINGS; }

uint32_t sui_timer_key(const sui_timer_t *t, int shown)
{
    if (!t || (!t->ringing && !pill_shown(t, shown))) return 0;
    uint32_t k = pill_shown(t, shown) ? (uint32_t)t->left_s * 4u + (t->paused ? 1u : 0u) + (uint32_t)t->count * 7919u : 3u;
    for (const char *p = t->name; *p; p++) k = k * 31u + (uint8_t)*p;
    if (t->ringing) k = k * 131u + 1u + (uint32_t)(t->ring_t * 2.f) % 2u;   // 2 Hz pulse
    return k | 1u;
}

// "pizza" -> "Pizza"
static void cap(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src);
    if (dst[0]) dst[0] = (char)toupper((unsigned char)dst[0]);
}

// top left; on the calendar over its "Updated" line, on Now Playing below the player card
static void draw_pill(sui_gfx_t *g, const sui_timer_t *t, int shown)
{
    char clk[16], name[48], more[16] = "";
    sui_timer_fmt(t->left_s, clk, sizeof(clk));
    cap(name, sizeof(name), t->paused ? "paused" : t->name);
    if (t->count > 1) snprintf(more, sizeof(more), "+%d", (t->count - 1) % 100);
    int cw = sui_text_w(&g_sui_font_body, clk);
    int nw = name[0] ? sui_text_w(&g_sui_font_small, name) : 0;
    if (nw > 180) nw = 180;
    int mw = more[0] ? sui_text_w(&g_sui_font_label, more) + 14 : 0;
    float h = 46, w = 58 + cw + (nw ? nw + 14 : 0) + mw + 18, x = 16, y = 14;
    if (shown == SUI_MODE_CALENDAR) { x = 34; y = SUI_H - 34 - h; }
    if (shown == SUI_MODE_MUSIC) { x = SUI_W - 16 - w; y = SUI_H - 8 - h; }
    sui_glass_t st = SUI_GLASS_LIGHT;
    st.tint_a = 235; st.border_a = 220; st.shadow_a = 40; st.blur = false;
    sui_glass(g, x, y, w, h, h / 2, &st);
    sui_circle(g, x + 24, y + h / 2, 16, t->paused ? INK_MUTED : TEAL, 255);
    sui_icon(g, SUI_IC_CLOCK, x + 24, y + h / 2, 19, WHITE, 255);
    int tx = (int)x + 48;
    tx += sui_text(g, &g_sui_font_body, tx, (int)(y + h / 2 + 9), clk, INK, 255, 0);
    if (nw) tx += 14 + sui_text(g, &g_sui_font_small, tx + 14, (int)(y + h / 2 + 7), name, INK_MUTED, 255, 180);
    if (mw) {
        sui_rrect(g, tx + 10, y + 11, mw, h - 22, (h - 22) / 2, TEAL, 60);
        sui_text(g, &g_sui_font_label, tx + 17, (int)(y + h / 2 + 6), more, INK, 255, 0);
    }
}

static void draw_card(sui_gfx_t *g, const sui_timer_t *t)
{
    bool hi = (int)(t->ring_t * 2.f) % 2 == 0;
    sui_shadow(g, CARD_X, CARD_Y, CARD_W, CARD_H, 30, 22, 90);
    sui_rrect(g, CARD_X, CARD_Y, CARD_W, CARD_H, 30, WHITE, 255);
    sui_rrect_stroke(g, CARD_X, CARD_Y, CARD_W, CARD_H, 30, 2.f, BRONZE, 200);
    float cx = SUI_W / 2.f, iy = CARD_Y + 54;
    sui_glow(g, cx, iy, hi ? 46 : 36, BRONZE, hi ? 110 : 60);
    sui_circle(g, cx, iy, 28, BRONZE, 255);
    sui_icon(g, SUI_IC_CLOCK, cx, iy, 32, WHITE, 255);
    sui_text_c(g, &g_sui_font_title, (int)cx, CARD_Y + 128, "Time's up!", INK, 255);
    char name[48], line[64];
    cap(name, sizeof(name), t->ring_name);
    if (name[0]) snprintf(line, sizeof(line), "%s timer", name);
    else snprintf(line, sizeof(line), "Your timer is done");
    sui_text_c(g, &g_sui_font_small, (int)cx, CARD_Y + 160, line, INK_MUTED, 255);
    sui_rrect(g, BTN_X, BTN_Y, BTN_W, BTN_H, BTN_H / 2, TEAL, 255);
    sui_text_c(g, &g_sui_font_title, (int)cx, BTN_Y + BTN_H / 2 + 13, "Dismiss", WHITE, 255);
}

void sui_timer_draw(sui_gfx_t *g, const sui_timer_t *t, int shown)
{
    if (!t) return;
    if (pill_shown(t, shown)) draw_pill(g, t, shown);
    if (t->ringing) draw_card(g, t);
}

bool sui_timer_dismiss_hit(const sui_timer_t *t, float x, float y)
{
    return t && t->ringing && x >= BTN_X - 24 && x <= BTN_X + BTN_W + 24 && y >= BTN_Y - 24 && y <= BTN_Y + BTN_H + 24;
}
