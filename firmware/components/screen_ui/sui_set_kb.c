// sui_set_kb.c -- the on-screen keyboard: layout, hit testing, typing, drawing.
#include "sui_settings_priv.h"

#define KB_Y 176
#define KEY_Y0 190
#define KEY_H 50
#define KEY_GAP 7
#define KEY_PITCH 77.6f
#define KEY_X0 12.f

/* ---------------------------------------------------------------- keyboard layout */
int sset_kb_keys(int layer, key_t_ *k)
{
    static const char *num = "1234567890";
    static const char *lo[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const char *up[3] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    static const char *sy[3] = {"!@#$%^&*()", "-_=+[]{}\\|", ";:'\",./?"};
    static char lbl[128][2];
    static bool lbl_init;
    if (!lbl_init) { for (int c = 0; c < 128; c++) { lbl[c][0] = (char)c; lbl[c][1] = 0; } lbl_init = true; }
    int n = 0;
    float p = KEY_PITCH, kh = KEY_H;
#define ROWY(r) (KEY_Y0 + (r) * (KEY_H + 8))
#define ADD(xu, wu, r, code_, label_) do { k[n].x = KEY_X0 + (xu) * p + KEY_GAP / 2.f; k[n].y = ROWY(r); \
        k[n].w = (wu) * p - KEY_GAP; k[n].h = kh; k[n].code = (code_); k[n].label = (label_); n++; } while (0)
    for (int i = 0; i < 10; i++) ADD(i, 1, 0, num[i], lbl[(int)num[i]]);
    if (layer != 3) {
        const char **L = layer == 0 ? lo : up;
        for (int i = 0; i < 10; i++) ADD(i, 1, 1, L[0][i], lbl[(int)L[0][i]]);
        for (int i = 0; i < 9; i++) ADD(0.5f + i, 1, 2, L[1][i], lbl[(int)L[1][i]]);
        ADD(0, 1.5f, 3, K_SHIFT, "");
        for (int i = 0; i < 7; i++) ADD(1.5f + i, 1, 3, L[2][i], lbl[(int)L[2][i]]);
        ADD(8.5f, 1.5f, 3, K_BKSP, "");
        ADD(0, 1.5f, 4, K_LAYER, "?123");
        ADD(1.5f, 1, 4, '@', "@");
        ADD(2.5f, 5.5f, 4, ' ', "space");
        ADD(8, 1, 4, '.', ".");
        ADD(9, 1, 4, '_', "_");
    } else {
        for (int i = 0; i < 10; i++) ADD(i, 1, 1, sy[0][i], lbl[(int)sy[0][i]]);
        for (int i = 0; i < 10; i++) ADD(i, 1, 2, sy[1][i], lbl[(int)sy[1][i]]);
        for (int i = 0; i < 8; i++) ADD(i, 1, 3, sy[2][i], lbl[(int)sy[2][i]]);
        ADD(8, 2, 3, K_BKSP, "");
        ADD(0, 1.5f, 4, K_LAYER, "ABC");
        ADD(1.5f, 1, 4, '<', "<");
        ADD(2.5f, 1, 4, '>', ">");
        ADD(3.5f, 4.5f, 4, ' ', "space");
        ADD(8, 1, 4, '~', "~");
        ADD(9, 1, 4, '`', "`");
    }
#undef ADD
#undef ROWY
    return n;
}

int sset_kb_hit(int layer, float x, float y)
{
    key_t_ k[48];
    int n = sset_kb_keys(layer, k);
    for (int i = 0; i < n; i++)
        if (in_rect(x, y, k[i].x - KEY_GAP / 2.f, k[i].y - 4, k[i].w + KEY_GAP, k[i].h + 8)) return i;
    return -1;
}

void sset_type_key(sui_mgr_t *m, int code, bool long_press)
{
    sui_set_t *s = &m->set;
    size_t n = strlen(s->text), max = s->field == 1 ? 32 : 64;
    s->caret_t = 0.f;
    if (code == K_SHIFT) {
        // tap = one capital, double tap = caps lock, tap again = lower case
        if (s->layer == 0) s->layer = s->shift_tap_t < 0.4f ? 2 : 1;
        else if (s->layer == 1) s->layer = s->shift_tap_t < 0.4f ? 2 : 0;
        else s->layer = 0;
        s->shift_tap_t = 0.f;
    } else if (code == K_LAYER) {
        s->layer = s->layer == 3 ? 0 : 3;
    } else if (code == K_BKSP) {
        if (long_press) s->text[0] = 0;
        else if (n) s->text[n - 1] = 0;
        s->last_key_t = 9.f;
    } else if (code >= 32 && code < 127) {
        if (n < max) { s->text[n] = (char)code; s->text[n + 1] = 0; s->last_key_t = 0.f; }
        if (s->layer == 1) s->layer = 0;
    }
    m->chime = SUI_CHIME_KEY;
    touch(s);
}

static void field_text(const sui_set_t *s, char *out, size_t on)
{
    size_t n = strlen(s->text);
    if (s->field == 1 || s->show_pw) { snprintf(out, on, "%s", s->text); return; }
    // password: dots, the last typed character shows for a moment
    size_t k = 0;
    for (size_t i = 0; i < n && k + 4 < on; i++) {
        if (i == n - 1 && s->last_key_t < 1.0f) out[k++] = s->text[i];
        else { out[k++] = (char)0xE2; out[k++] = (char)0x80; out[k++] = (char)0xA2; }
    }
    out[k] = 0;
}

float sset_caret_x(const sui_set_t *s)
{
    char vis[200], fit[200];
    field_text(s, vis, sizeof(vis));
    sset_tail_fit(&g_sui_font_body, vis, fit, sizeof(fit), FLD_W - 100);
    return FLD_X + 22 + sui_text_w(&g_sui_font_body, fit) + 2;
}

/* ---------------------------------------------------------------- keyboard page */
void sset_draw_kb(sui_gfx_t *g, const sui_mgr_t *m, float e)
{
    const sui_set_t *s = &m->set;
    float ke = ease_out(s->page_t / 0.32f);
    int a = (int)(255 * e);
    // title + cancel
    char title[80];
    if (s->field == 1) snprintf(title, sizeof(title), "Other network");
    else snprintf(title, sizeof(title), "Join \xE2\x80\x9C%s\xE2\x80\x9D", s->kb_ssid);
    sui_text(g, &g_sui_font_label, 36, 34, s->field == 1 ? "NETWORK NAME" : "PASSWORD", TEAL, a, 0);
    sui_text(g, &g_sui_font_title, 34, 70, title, INK, a, CANCEL_X - 50);
    sset_pill_button(g, CANCEL_X, CANCEL_Y, CANCEL_W, CANCEL_H, "Cancel", (sui_icon_t)-1, false, false, a, INK);
    // field
    sui_shadow(g, FLD_X, FLD_Y + 2, FLD_W, FLD_H, 20, 10, (int)(30 * e));
    sui_rrect(g, FLD_X, FLD_Y, FLD_W, FLD_H, 20, 0xFFFFFF, (int)(225 * e));
    sui_rrect_stroke(g, FLD_X, FLD_Y, FLD_W, FLD_H, 20, 2.f, TEAL, (int)(200 * e));
    char vis[200], fit[200];
    field_text(s, vis, sizeof(vis));
    if (vis[0]) {
        sset_tail_fit(&g_sui_font_body, vis, fit, sizeof(fit), FLD_W - 100);
        sui_text(g, &g_sui_font_body, FLD_X + 22, FLD_Y + 41, fit, INK, a, 0);
    } else {
        const char *ph = s->field == 1 ? "Type the network's name" : (s->hidden ? "Password (empty if open)" : "Type the Wi-Fi password");
        sui_text(g, &g_sui_font_body, FLD_X + 22, FLD_Y + 41, ph, INK_MUTED, (int)(150 * e), FLD_W - 100);
    }
    if (s->field == 0) {
        float ex = FLD_X + FLD_W - 34, ey = FLD_Y + FLD_H / 2.f;
        if (s->press == B_EYE) sui_circle(g, ex, ey, 22, SEAFOAM, (int)(160 * e));
        sui_icon(g, s->show_pw ? SUI_IC_EYE_OFF : SUI_IC_EYE, ex, ey, 26, INK_MUTED, a);
    }
    // join / next
    bool ok = sset_pw_ok(s);
    bool jp = s->press == B_JOIN && s->press_t < 0.3f;
    float jx = JOIN_X + (jp ? 2 : 0), jy = FLD_Y + (jp ? 2 : 0), jw = JOIN_W - (jp ? 4 : 0), jh = FLD_H - (jp ? 4 : 0);
    if (ok) sui_shadow(g, jx, jy + 3, jw, jh, 20, 10, (int)(60 * e));
    sui_rrect(g, jx, jy, jw, jh, 20, ok ? INK : 0xFFFFFF, (int)((ok ? 255 : 120) * e));
    sui_text_c(g, &g_sui_font_body, (int)(jx + jw / 2), (int)(jy + 41), s->field == 1 ? "Next" : "Join", ok ? SEAFOAM : INK_MUTED, a);
    // hint
    size_t n = strlen(s->text);
    char hint[96];
    if (s->field == 1) snprintf(hint, sizeof(hint), "Exactly as it's spelled, capitals too");
    else if (n && n < 8) snprintf(hint, sizeof(hint), "%u more character%s (Wi-Fi passwords have at least 8)", (unsigned)(8 - n), 8 - n == 1 ? "" : "s");
    else if (n) snprintf(hint, sizeof(hint), "%u characters", (unsigned)n);
    else snprintf(hint, sizeof(hint), "Hold the delete key to clear  \xC2\xB7  double-tap shift for caps lock");
    sui_text(g, &g_sui_font_label, FLD_X + 6, FLD_Y + FLD_H + 24, hint, INK_MUTED, a, FLD_W);
    // keyboard plate (slides up)
    float off = (1.f - ke) * (SUI_H - KB_Y + 20);
    sui_glass_t pl = {.tint_a = (int)(110 * e), .tint = 0xFFFFFF, .border_a = (int)(170 * e), .shadow_a = (int)(60 * e), .blur = false};
    sui_glass(g, 0, KB_Y + off, SUI_W, SUI_H - KB_Y + 40, 28, &pl);
    key_t_ k[48];
    int nk = sset_kb_keys(s->layer, k);
    for (int i = 0; i < nk; i++) {
        float x = k[i].x, y = k[i].y + off, w = k[i].w, h = k[i].h;
        bool pr = s->press == B_KEY + i && s->press_t < 0.3f;
        bool special = k[i].code < 32;
        bool on = (k[i].code == K_SHIFT && s->layer >= 1 && s->layer <= 2);
        uint32_t fill = pr ? SEAFOAM : (special || on ? 0xE4F3EE : 0xFFFFFF);
        int fa = pr ? 255 : (special ? 170 : 215);
        if (on) { fill = INK; fa = 230; }
        if (pr) { x -= 3; y -= 6; w += 6; h += 6; }          // pressed key pops up a little
        sui_rrect(g, x, y + 2, w, h, 12, 0x0B1F1A, (int)(26 * e));
        sui_rrect(g, x, y, w, h, 12, fill, (int)(fa * e));
        float cx = x + w / 2, cy = y + h / 2;
        if (k[i].code == K_SHIFT) {
            sui_icon(g, SUI_IC_SHIFT, cx, cy, 24, on ? SEAFOAM : INK, a);
            if (s->layer == 2) sui_rrect(g, cx - 8, cy + 15, 16, 3, 1.5f, SEAFOAM, a);
        } else if (k[i].code == K_BKSP) {
            sui_icon(g, SUI_IC_BACKSPACE, cx, cy, 26, INK, a);
        } else {
            const sui_font_t *f = (k[i].code == K_LAYER || k[i].code == ' ') ? &g_sui_font_small : &g_sui_font_body;
            sui_text_c(g, f, (int)cx, (int)(cy + (f == &g_sui_font_body ? 9 : 7)), k[i].label,
                       k[i].code == ' ' ? INK_MUTED : INK, a);
        }
    }
}

// where a key is on the keyboard (centre), for the simulator's scripted typing; false = not on that layer
bool sui_settings_key_pos(int layer, int code, float *x, float *y)
{
    key_t_ k[48];
    int n = sset_kb_keys(layer, k);
    for (int i = 0; i < n; i++)
        if (k[i].code == code) { *x = k[i].x + k[i].w / 2; *y = k[i].y + k[i].h / 2; return true; }
    return false;
}
