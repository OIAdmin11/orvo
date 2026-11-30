// sui_wx_view.c -- the weather card's scene: sky gradient, a light glass card with the temperature,
// condition, high / low and a tip from mini Orvo, and a forecast strip. Drawn once into a static
// layer; only the art area (ZX..ZX+ZW) is redrawn while it animates (15 fps).
#include "sui_views_priv.h"

#define ZX 20
#define ZY 24
#define ZW 380
#define ZH 300
#define CX 432
#define CY 30
#define CW 348
#define CH 290
#define SX 20
#define SY 336
#define SW 760
#define SH 128
#define FPS 15.f

static uint32_t mix(uint32_t a, uint32_t b, float t)
{
    int r = (int)(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t);
    int gg = (int)(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t);
    int bl = (int)((a & 255) * (1 - t) + (b & 255) * t);
    return (uint32_t)(r << 16 | gg << 8 | bl);
}

static void sky(sui_gfx_t *g, sui_wx_cond_t c, bool night)
{
    static const uint32_t k[SUI_WX_COUNT][2] = {
        {0x86CDEB, 0xDDF3EC}, {0x16243F, 0x3A5683}, {0x9BCFE4, 0xDCEFEA}, {0x9CB0BC, 0xD8E1E5}, {0xA9B8C1, 0xE1E7EA},
        {0x6F8A9E, 0xBACAD3}, {0x55657A, 0x99A8B7}, {0x4A5468, 0x8C97AA}, {0x444E62, 0x86929F}, {0xB3C8D8, 0xEEF4F8},
        {0x9DB0C0, 0xDCE5EC}, {0x93A7B8, 0xD5DFE7}, {0x8FCFB8, 0xD6EFE5}, {0x8B8FB5, 0xD2D4E6}};
    uint32_t top = k[c][0], bot = k[c][1];
    if (night && c != SUI_WX_CLEAR_NIGHT) {
        float d = (c == SUI_WX_SUNNY || c == SUI_WX_PARTLY) ? 1.f : 0.55f;
        top = mix(top, k[SUI_WX_CLEAR_NIGHT][0], d);
        bot = mix(bot, k[SUI_WX_CLEAR_NIGHT][1], d);
    }
    sui_vgrad(g, 0, 0, SUI_W, SUI_H, top, bot);
}

// a soft white card (plain fill: cheaper than glass and no sheen seam over the dark skies)
static void panel(sui_gfx_t *g, float x, float y, float w, float h, float r, int a)
{
    sui_shadow(g, x, y, w, h, r, 14, 50);
    sui_rrect(g, x, y, w, h, r, 0xFFFFFF, a);
    sui_rrect_stroke(g, x, y, w, h, r, 1.5f, 0xFFFFFF, 255);
}

// "72°" in a normal font (the huge font has digits only: see big_temp)
static int deg(char *b, size_t n, int v) { return v == SUI_WX_NONE ? snprintf(b, n, "--") : snprintf(b, n, "%d\xC2\xB0", v); }

static void big_temp(sui_gfx_t *g, int x, int y, int v, char unit)
{
    char b[12];
    if (v < 0) { sui_rrect(g, x, y - 38, 30, 9, 4, INK, 255); x += 40; }
    snprintf(b, sizeof(b), "%d", v < 0 ? -v : v);
    int w = sui_text(g, &g_sui_font_huge, x, y, b, INK, 255, 0);
    sui_ring(g, x + w + 14, y - 54, 8, 4.f, INK, 255);
    char u[2] = {unit, 0};
    sui_text(g, &g_sui_font_title, x + w + 26, y - 26, u, INK_MUTED, 255, 0);
}

static const char *tip(sui_wx_cond_t c, bool night, int temp, char unit)
{
    int cold = unit == 'C' ? 2 : 35, hot = unit == 'C' ? 30 : 86;
    switch (c) {
    case SUI_WX_RAIN: return "Umbrella time!";
    case SUI_WX_POURING: return "Big rain. Stay dry!";
    case SUI_WX_STORM: case SUI_WX_STORM_RAIN: return "Stay cozy inside!";
    case SUI_WX_SNOW: return "Snowball time!";
    case SUI_WX_SLEET: return "Slippery out there!";
    case SUI_WX_HAIL: return "Hail! Stay inside!";
    case SUI_WX_WINDY: return "Hold onto your hat!";
    case SUI_WX_FOG: return "Foggy! Go slow.";
    default: break;
    }
    if (temp != SUI_WX_NONE && temp <= cold) return "Bundle up!";
    if (temp != SUI_WX_NONE && temp >= hot) return "Stay cool, drink water!";
    if (night) return c == SUI_WX_CLOUDY ? "Cozy night in" : "Starry night!";
    return c == SUI_WX_SUNNY ? "Sunglasses on!" : c == SUI_WX_PARTLY ? "Nice mix today!" : "Grey skies today";
}

static void card(sui_gfx_t *g, const sui_wx_t *w, time_t now)
{
    const sui_weather_t *d = &w->data;
    bool tmr = w->view == SUI_WX_ASK_TOMORROW && d->n_day > 1;
    const sui_wx_item_t *it = tmr ? &d->day[1] : NULL;
    sui_wx_cond_t c = (sui_wx_cond_t)(tmr ? it->cond : d->cond);
    bool night = !tmr && d->night;
    int temp = tmr ? it->temp : d->temp, hi = tmr ? it->temp : d->hi, lo = tmr ? it->low : d->lo;
    panel(g, CX, CY, CW, CH, 26, 236);
    sui_text(g, &g_sui_font_label, CX + 26, CY + 38, tmr ? "TOMORROW" : night ? "TONIGHT" : "RIGHT NOW", TEAL, 255, 0);
    big_temp(g, CX + 22, CY + 128, temp, d->unit);
    mini_orvo(g, CX + CW - 98, CY + 24, 76, 56, 1.f);
    sui_text(g, &g_sui_font_title, CX + 26, CY + 172, sui_wx_cond_label(c, night), INK, 255, CW - 50);
    char line[64], a[12], b[12];
    deg(a, sizeof(a), hi);
    deg(b, sizeof(b), lo);
    if (hi != SUI_WX_NONE) { snprintf(line, sizeof(line), "High %s  \xC2\xB7  Low %s", a, b); sui_text(g, &g_sui_font_small, CX + 26, CY + 204, line, INK, 255, CW - 50); }
    line[0] = 0;
    if (tmr && it->pop != SUI_WX_NONE) snprintf(line, sizeof(line), "Chance of rain %d%%", it->pop);
    else if (!tmr && d->humidity != SUI_WX_NONE && d->wind != SUI_WX_NONE) snprintf(line, sizeof(line), "Humidity %d%%  \xC2\xB7  Wind %d %s", d->humidity, d->wind, d->wind_unit);
    else if (!tmr && d->humidity != SUI_WX_NONE) snprintf(line, sizeof(line), "Humidity %d%%", d->humidity);
    if (d->updated && now - d->updated > 3600) snprintf(line, sizeof(line), "Updated %d h ago", (int)((now - d->updated) / 3600));
    if (line[0]) sui_text(g, &g_sui_font_label, CX + 26, CY + 230, line, INK_MUTED, 255, CW - 50);
    const char *say = tip(c, night, temp, d->unit);
    int bw = sui_text_w(&g_sui_font_small, say) + 30;
    if (bw > CW - 44) bw = CW - 44;
    float bx = CX + CW - 22 - bw, by = CY + CH - 52;
    sui_rrect(g, bx, by, bw, 38, 19, 0xFFFFFF, 240);
    sui_tri(g, bx + bw - 44, by + 2, bx + bw - 22, by + 2, bx + bw - 30, by - 12, 0xFFFFFF, 240);
    sui_text(g, &g_sui_font_small, (int)bx + 15, (int)by + 26, say, INK, 255, bw - 26);
}

static void strip(sui_gfx_t *g, const sui_wx_t *w, time_t now, bool h24)
{
    const sui_weather_t *d = &w->data;
    bool daily = w->view != SUI_WX_ASK_NOW && d->n_day > 0;
    int n = daily ? d->n_day : d->n_hour;
    const sui_wx_item_t *its = daily ? d->day : d->hour;
    panel(g, SX, SY, SW, SH, 24, 190);
    if (n <= 0) { sui_text_c(g, &g_sui_font_small, SX + SW / 2, SY + SH / 2 + 8, "No forecast yet", INK_MUTED, 255); return; }
    float cw = (float)SW / n;
    struct tm t0;
    localtime_r(&now, &t0);
    for (int i = 0; i < n; i++) {
        const sui_wx_item_t *it = &its[i];
        float x = SX + cw * i + cw / 2;
        time_t tt = (time_t)it->t;
        struct tm tm;
        localtime_r(&tt, &tm);
        char lab[16], a[12], b[12];
        if (daily) snprintf(lab, sizeof(lab), "%s", tm.tm_yday == t0.tm_yday ? "Today" : k_wday3[tm.tm_wday]);
        else if (h24) snprintf(lab, sizeof(lab), "%02d:00", tm.tm_hour);
        else snprintf(lab, sizeof(lab), "%d %s", tm.tm_hour % 12 ? tm.tm_hour % 12 : 12, tm.tm_hour < 12 ? "AM" : "PM");
        if (daily && w->view == SUI_WX_ASK_TOMORROW && i == 1) sui_rrect(g, x - cw / 2 + 8, SY + 8, cw - 16, SH - 16, 18, 0xFFFFFF, 170);
        sui_text_c(g, &g_sui_font_label, (int)x, SY + 28, lab, INK_MUTED, 255);
        sui_wx_art(g, (sui_wx_cond_t)it->cond, it->night, x - 8, SY + 66, 0.25f, 0.f, false);
        if (it->pop != SUI_WX_NONE && it->pop >= 20) {
            snprintf(a, sizeof(a), "%d%%", it->pop);
            sui_text(g, &g_sui_font_label, (int)(x + 26), SY + 84, a, 0x2F7FC0, 255, 0);
        }
        deg(a, sizeof(a), it->temp);
        if (daily && it->low != SUI_WX_NONE) {
            deg(b, sizeof(b), it->low);
            int wa = sui_text_w(&g_sui_font_body, a), wb = sui_text_w(&g_sui_font_small, b);
            int x0 = (int)x - (wa + 8 + wb) / 2;
            sui_text(g, &g_sui_font_body, x0, SY + 114, a, INK, 255, 0);
            sui_text(g, &g_sui_font_small, x0 + wa + 8, SY + 114, b, INK_MUTED, 255, 0);
        } else {
            sui_text_c(g, &g_sui_font_body, (int)x, SY + 114, a, INK, 255);
        }
    }
}

static void draw_static(sui_wx_t *w, uint8_t *tmp, time_t now, bool h24)
{
    sui_gfx_t g;
    sui_gfx_init(&g, w->stat, tmp);
    const sui_weather_t *d = &w->data;
    bool tmr = w->view == SUI_WX_ASK_TOMORROW && d->n_day > 1;
    sky(&g, (sui_wx_cond_t)(tmr ? d->day[1].cond : d->cond), !tmr && d->night);
    card(&g, w, now);
    strip(&g, w, now, h24);
}

const uint16_t *sui_wx_frame(sui_wx_t *w, uint8_t *tmp, time_t now, bool h24, float *a, bool *dirty)
{
    *a = 0.f;
    if (!w || !w->on || !w->frame || !w->stat) {
        if (w && w->live_key) { *dirty = true; w->live_key = 0; w->key = 0; }
        return NULL;
    }
    const sui_weather_t *d = &w->data;
    uint32_t k = (w->version * 31u + (uint32_t)w->view) * 1021u + (uint32_t)(d->updated && now - d->updated > 3600 ? (now - d->updated) / 3600 : 0);
    k = (k * 31u + (h24 ? 1u : 0u)) | 1u;
    bool full = k != w->key;
    if (full) { draw_static(w, tmp, now, h24); sui_frame_copy(w->frame, w->stat); w->key = k; }
    uint32_t lk = (uint32_t)(w->t * FPS) + 1u;
    if (full || lk != w->live_key) {
        if (!full) sui_frame_copy_rect(w->frame, w->stat, ZX, ZY, ZW, ZH);
        sui_gfx_t g;
        sui_gfx_init(&g, w->frame, tmp);
        sui_gfx_clip(&g, ZX, ZY, ZX + ZW, ZY + ZH);
        bool tmr = w->view == SUI_WX_ASK_TOMORROW && d->n_day > 1;
        sui_wx_art(&g, (sui_wx_cond_t)(tmr ? d->day[1].cond : d->cond), !tmr && d->night, ZX + ZW / 2.f, ZY + ZH / 2.f, 1.f, w->t, true);
        w->live_key = lk;
        *dirty = true;
    }
    float e = w->fade;
    *a = e * e * (3.f - 2.f * e);
    if (*a < 1.f) *dirty = true;
    return w->frame;
}
