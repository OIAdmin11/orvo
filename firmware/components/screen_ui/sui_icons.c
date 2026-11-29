// sui_icons.c -- vector icons drawn from primitives (no bitmaps).
#include "sui_gfx_priv.h"

/* ---------------------------------------------------------------- icons */
void sui_icon(sui_gfx_t *g, sui_icon_t ic, float cx, float cy, float s, uint32_t c, int a)
{
    float u = s / 24.f;                                    // icons are designed on a 24-unit grid
#define X(v) (cx + ((v) - 12) * u)
#define Y(v) (cy + ((v) - 12) * u)
    switch (ic) {
    case SUI_IC_FACE:                                      // Orvo's little screen face
        sui_rrect_stroke(g, X(2), Y(4), 20 * u, 16 * u, 4.5f * u, 2.2f * u, c, a);
        sui_ellipse(g, X(8.5f), Y(10.5f), 1.4f * u, 2.4f * u, c, a);
        sui_ellipse(g, X(15.5f), Y(10.5f), 1.4f * u, 2.4f * u, c, a);
        sui_line(g, X(9), Y(15), X(12), Y(16.6f), 1.8f * u, c, a);
        sui_line(g, X(12), Y(16.6f), X(15), Y(15), 1.8f * u, c, a);
        break;
    case SUI_IC_PHOTOS:
        sui_rrect_stroke(g, X(2), Y(4), 20 * u, 16 * u, 3.5f * u, 2.2f * u, c, a);
        sui_circle(g, X(16), Y(9), 2.0f * u, c, a);
        sui_tri(g, X(4), Y(18.5f), X(10), Y(10.5f), X(15), Y(18.5f), c, a);
        sui_tri(g, X(11), Y(18.5f), X(15.5f), Y(13), X(20), Y(18.5f), c, a);
        break;
    case SUI_IC_CALENDAR:
        sui_rrect_stroke(g, X(3), Y(5), 18 * u, 16 * u, 3.5f * u, 2.2f * u, c, a);
        sui_rrect(g, X(3), Y(5), 18 * u, 5 * u, 3 * u, c, a);
        sui_line(g, X(8), Y(3), X(8), Y(6.5f), 2.2f * u, c, a);
        sui_line(g, X(16), Y(3), X(16), Y(6.5f), 2.2f * u, c, a);
        for (int i = 0; i < 3; i++) for (int j = 0; j < 2; j++) sui_circle(g, X(7.5f + i * 4.5f), Y(13.5f + j * 3.8f), 1.2f * u, c, a);
        break;
    case SUI_IC_PLAY: sui_tri(g, X(7), Y(4), X(7), Y(20), X(20), Y(12), c, a); break;
    case SUI_IC_PAUSE:
        sui_rrect(g, X(6), Y(4), 4.5f * u, 16 * u, 1.6f * u, c, a);
        sui_rrect(g, X(13.5f), Y(4), 4.5f * u, 16 * u, 1.6f * u, c, a);
        break;
    case SUI_IC_NEXT:
        sui_tri(g, X(4), Y(5), X(4), Y(19), X(15), Y(12), c, a);
        sui_rrect(g, X(16), Y(5), 3.5f * u, 14 * u, 1.4f * u, c, a);
        break;
    case SUI_IC_PREV:
        sui_tri(g, X(20), Y(5), X(20), Y(19), X(9), Y(12), c, a);
        sui_rrect(g, X(4.5f), Y(5), 3.5f * u, 14 * u, 1.4f * u, c, a);
        break;
    case SUI_IC_PIN:
        sui_line(g, X(12), Y(13), X(12), Y(21), 2.2f * u, c, a);
        sui_rrect(g, X(6.5f), Y(11), 11 * u, 3 * u, 1.5f * u, c, a);
        sui_tri(g, X(8.5f), Y(12), X(15.5f), Y(12), X(12), Y(5), c, a);
        sui_circle(g, X(12), Y(5), 3.2f * u, c, a);
        break;
    case SUI_IC_SHUFFLE:
        sui_line(g, X(3), Y(7), X(16), Y(17), 2.2f * u, c, a);
        sui_line(g, X(3), Y(17), X(16), Y(7), 2.2f * u, c, a);
        sui_tri(g, X(15), Y(3.5f), X(15), Y(10.5f), X(21), Y(7), c, a);
        sui_tri(g, X(15), Y(13.5f), X(15), Y(20.5f), X(21), Y(17), c, a);
        break;
    case SUI_IC_CLOCK:
        sui_ring(g, X(12), Y(12), 9 * u, 2.2f * u, c, a);
        sui_line(g, X(12), Y(12), X(12), Y(7), 2.2f * u, c, a);
        sui_line(g, X(12), Y(12), X(15.5f), Y(14), 2.2f * u, c, a);
        break;
    case SUI_IC_MOON:
        sui_ring(g, X(12), Y(12), 8 * u, 2.2f * u, c, a);
        sui_circle(g, X(9), Y(10), 2 * u, c, a);
        break;
    case SUI_IC_NOTE:                                      // two beamed eighth notes
        sui_ellipse(g, X(6.5f), Y(18), 3.2f * u, 2.5f * u, c, a);
        sui_ellipse(g, X(16.5f), Y(16), 3.2f * u, 2.5f * u, c, a);
        sui_line(g, X(9.2f), Y(18), X(9.2f), Y(5.5f), 2.0f * u, c, a);
        sui_line(g, X(19.2f), Y(16), X(19.2f), Y(3.5f), 2.0f * u, c, a);
        sui_line(g, X(9.2f), Y(5.5f), X(19.2f), Y(3.5f), 3.2f * u, c, a);
        break;
    case SUI_IC_BOOK:                                      // open book
        sui_line(g, X(12), Y(6), X(12), Y(20), 2.0f * u, c, a);
        sui_line(g, X(12), Y(6), X(3), Y(4.5f), 2.0f * u, c, a);
        sui_line(g, X(12), Y(6), X(21), Y(4.5f), 2.0f * u, c, a);
        sui_line(g, X(3), Y(4.5f), X(3), Y(18.5f), 2.0f * u, c, a);
        sui_line(g, X(21), Y(4.5f), X(21), Y(18.5f), 2.0f * u, c, a);
        sui_line(g, X(3), Y(18.5f), X(12), Y(20), 2.0f * u, c, a);
        sui_line(g, X(21), Y(18.5f), X(12), Y(20), 2.0f * u, c, a);
        break;
    case SUI_IC_BACK30:
    case SUI_IC_FWD30: {                                   // circular arrow with "30"
        bool fw = ic == SUI_IC_FWD30;
        // gap at the top; the arrowhead sits at the gap end on the side of travel
        float ga = -1.5708f, gap = 0.75f;
        sui_arc(g, X(12), Y(12.5f), 9.f * u, 2.0f * u, ga + gap, ga + 6.2832f - gap * 0.35f, c, a);
        float hx = fw ? X(14.6f) : X(9.4f), hy = Y(3.5f);
        if (fw) sui_tri(g, hx + 3.6f * u, hy, hx - 1.2f * u, hy - 3.4f * u, hx - 1.2f * u, hy + 3.4f * u, c, a);
        else sui_tri(g, hx - 3.6f * u, hy, hx + 1.2f * u, hy - 3.4f * u, hx + 1.2f * u, hy + 3.4f * u, c, a);
        const sui_font_t *f = s >= 40 ? &g_sui_font_small : &g_sui_font_label;
        sui_text_c(g, f, (int)X(12), (int)(Y(12.5f) + f->ascent * 0.36f), "30", c, a);
        break;
    }
    case SUI_IC_VOL:
    case SUI_IC_VOL_LO:
        sui_rrect(g, X(3), Y(9), 4.5f * u, 6 * u, 1.2f * u, c, a);
        sui_tri(g, X(6), Y(9.2f), X(12.5f), Y(3.5f), X(12.5f), Y(12), c, a);
        sui_tri(g, X(6), Y(14.8f), X(12.5f), Y(20.5f), X(12.5f), Y(12), c, a);
        sui_arc(g, X(12.5f), Y(12), 4.2f * u, 2.0f * u, -0.8f, 0.8f, c, a);
        if (ic == SUI_IC_VOL) sui_arc(g, X(12.5f), Y(12), 8.4f * u, 2.0f * u, -0.85f, 0.85f, c, a);
        break;
    case SUI_IC_SPARK:
        sui_ellipse(g, X(12), Y(12), 1.8f * u, 9 * u, c, a);
        sui_ellipse(g, X(12), Y(12), 9 * u, 1.8f * u, c, a);
        sui_circle(g, X(12), Y(12), 2.6f * u, c, a);
        break;
    case SUI_IC_GEAR:                                      // 8 rounded teeth around a ring
        for (int i = 0; i < 8; i++) {
            float an = i * 0.7853982f;
            float ca = cosf(an), sa = sinf(an);
            sui_line(g, X(12 + 6.5f * ca), Y(12 + 6.5f * sa), X(12 + 9.6f * ca), Y(12 + 9.6f * sa), 3.6f * u, c, a);
        }
        sui_ring(g, X(12), Y(12), 6.2f * u, 3.0f * u, c, a);
        break;
    case SUI_IC_WIFI:                                      // three arcs + dot, fanned upwards
        sui_circle(g, X(12), Y(19), 2.0f * u, c, a);
        for (int i = 0; i < 3; i++) sui_arc(g, X(12), Y(19), (5.f + i * 4.6f) * u, 2.2f * u, -2.36f, -0.785f, c, a);
        break;
    case SUI_IC_LOCK:
        sui_rrect(g, X(5), Y(10.5f), 14 * u, 10.5f * u, 2.4f * u, c, a);
        sui_arc(g, X(12), Y(10.5f), 4.6f * u, 2.2f * u, -3.1416f, 0.f, c, a);
        sui_line(g, X(7.4f), Y(10.5f), X(7.4f), Y(11.5f), 2.2f * u, c, a);
        sui_line(g, X(16.6f), Y(10.5f), X(16.6f), Y(11.5f), 2.2f * u, c, a);
        break;
    case SUI_IC_REFRESH: {                                 // circular arrow, clockwise
        sui_arc(g, X(12), Y(12), 8.f * u, 2.2f * u, -1.2f, 4.2f, c, a);
        float hx = X(12) + 8.f * u * cosf(-1.2f), hy = Y(12) + 8.f * u * sinf(-1.2f);
        sui_tri(g, hx + 4.2f * u, hy + 0.6f * u, hx - 1.6f * u, hy - 3.6f * u, hx - 1.0f * u, hy + 3.8f * u, c, a);
        break;
    }
    case SUI_IC_CLOSE:
        sui_line(g, X(6), Y(6), X(18), Y(18), 2.4f * u, c, a);
        sui_line(g, X(18), Y(6), X(6), Y(18), 2.4f * u, c, a);
        break;
    case SUI_IC_CHECK:
        sui_line(g, X(5), Y(12.5f), X(10), Y(17.5f), 2.8f * u, c, a);
        sui_line(g, X(10), Y(17.5f), X(19.5f), Y(7), 2.8f * u, c, a);
        break;
    case SUI_IC_BACKSPACE:
        sui_line(g, X(9), Y(5.5f), X(21), Y(5.5f), 2.0f * u, c, a);
        sui_line(g, X(21), Y(5.5f), X(21), Y(18.5f), 2.0f * u, c, a);
        sui_line(g, X(21), Y(18.5f), X(9), Y(18.5f), 2.0f * u, c, a);
        sui_line(g, X(9), Y(5.5f), X(2.5f), Y(12), 2.0f * u, c, a);
        sui_line(g, X(9), Y(18.5f), X(2.5f), Y(12), 2.0f * u, c, a);
        sui_line(g, X(11.5f), Y(9), X(17.5f), Y(15), 2.0f * u, c, a);
        sui_line(g, X(17.5f), Y(9), X(11.5f), Y(15), 2.0f * u, c, a);
        break;
    case SUI_IC_SHIFT:                                     // hollow up arrow
        sui_line(g, X(12), Y(3.5f), X(3.5f), Y(12.5f), 2.0f * u, c, a);
        sui_line(g, X(12), Y(3.5f), X(20.5f), Y(12.5f), 2.0f * u, c, a);
        sui_line(g, X(3.5f), Y(12.5f), X(8), Y(12.5f), 2.0f * u, c, a);
        sui_line(g, X(20.5f), Y(12.5f), X(16), Y(12.5f), 2.0f * u, c, a);
        sui_line(g, X(8), Y(12.5f), X(8), Y(19.5f), 2.0f * u, c, a);
        sui_line(g, X(16), Y(12.5f), X(16), Y(19.5f), 2.0f * u, c, a);
        sui_line(g, X(8), Y(19.5f), X(16), Y(19.5f), 2.0f * u, c, a);
        break;
    case SUI_IC_EYE:
    case SUI_IC_EYE_OFF:
        sui_arc(g, X(12), Y(20), 11.f * u, 2.0f * u, -2.38f, -0.76f, c, a);
        sui_arc(g, X(12), Y(4), 11.f * u, 2.0f * u, 0.76f, 2.38f, c, a);
        sui_circle(g, X(12), Y(12), 3.4f * u, c, a);
        if (ic == SUI_IC_EYE_OFF) sui_line(g, X(4), Y(4), X(20), Y(20), 2.2f * u, c, a);
        break;
    case SUI_IC_PLUS:
        sui_line(g, X(12), Y(5), X(12), Y(19), 2.4f * u, c, a);
        sui_line(g, X(5), Y(12), X(19), Y(12), 2.4f * u, c, a);
        break;
    case SUI_IC_MIC:
    case SUI_IC_MIC_OFF:                                   // capsule mic on a stand
        sui_rrect(g, X(8.6f), Y(2.5f), 6.8f * u, 11.5f * u, 3.4f * u, c, a);
        sui_arc(g, X(12), Y(10.5f), 6.2f * u, 2.0f * u, 0.f, 3.1416f, c, a);
        sui_line(g, X(12), Y(16.7f), X(12), Y(20.5f), 2.0f * u, c, a);
        sui_line(g, X(8.5f), Y(20.8f), X(15.5f), Y(20.8f), 2.0f * u, c, a);
        if (ic == SUI_IC_MIC_OFF) sui_line(g, X(4), Y(3.5f), X(20), Y(20.5f), 2.4f * u, c, a);
        break;
    case SUI_IC_SUN:
        sui_circle(g, X(12), Y(12), 4.4f * u, c, a);
        for (int i = 0; i < 8; i++) {
            float an = i * 0.7853982f, ca = cosf(an), sa = sinf(an);
            sui_line(g, X(12 + 7.2f * ca), Y(12 + 7.2f * sa), X(12 + 9.8f * ca), Y(12 + 9.8f * sa), 2.0f * u, c, a);
        }
        break;
    case SUI_IC_GLOBE:
        sui_ring(g, X(12), Y(12), 9.f * u, 2.0f * u, c, a);
        sui_line(g, X(3.5f), Y(12), X(20.5f), Y(12), 1.8f * u, c, a);
        sui_arc(g, X(19), Y(12), 9.5f * u, 1.8f * u, 2.3f, 3.98f, c, a);
        sui_arc(g, X(5), Y(12), 9.5f * u, 1.8f * u, -0.84f, 0.84f, c, a);
        break;
    case SUI_IC_HOME:
        sui_line(g, X(3.5f), Y(11.5f), X(12), Y(4), 2.3f * u, c, a);
        sui_line(g, X(12), Y(4), X(20.5f), Y(11.5f), 2.3f * u, c, a);
        sui_rrect_stroke(g, X(6.2f), Y(10.5f), 11.6f * u, 9.8f * u, 1.6f * u, 2.1f * u, c, a);
        sui_rrect(g, X(10.4f), Y(14.5f), 3.2f * u, 5.8f * u, 1.f * u, c, a);
        break;
    case SUI_IC_INFO:
        sui_ring(g, X(12), Y(12), 9.f * u, 2.0f * u, c, a);
        sui_circle(g, X(12), Y(7.6f), 1.5f * u, c, a);
        sui_line(g, X(12), Y(11), X(12), Y(16.8f), 2.3f * u, c, a);
        break;
    case SUI_IC_RESET: {                                   // counter-clockwise arrow
        sui_arc(g, X(12), Y(12), 8.f * u, 2.2f * u, -2.0f, 3.4f, c, a);
        float hx = X(12) + 8.f * u * cosf(-2.0f), hy = Y(12) + 8.f * u * sinf(-2.0f);
        sui_tri(g, hx - 4.2f * u, hy + 0.2f * u, hx + 1.8f * u, hy - 3.8f * u, hx + 1.4f * u, hy + 3.6f * u, c, a);
        break;
    }
    case SUI_IC_SHIELD:
        sui_line(g, X(12), Y(3), X(19.5f), Y(6), 2.1f * u, c, a);
        sui_line(g, X(12), Y(3), X(4.5f), Y(6), 2.1f * u, c, a);
        sui_line(g, X(19.5f), Y(6), X(19), Y(12.5f), 2.1f * u, c, a);
        sui_line(g, X(4.5f), Y(6), X(5), Y(12.5f), 2.1f * u, c, a);
        sui_line(g, X(19), Y(12.5f), X(12), Y(21), 2.1f * u, c, a);
        sui_line(g, X(5), Y(12.5f), X(12), Y(21), 2.1f * u, c, a);
        sui_line(g, X(8.4f), Y(12), X(11), Y(14.6f), 2.0f * u, c, a);
        sui_line(g, X(11), Y(14.6f), X(15.8f), Y(9.4f), 2.0f * u, c, a);
        break;
    case SUI_IC_CHEVRON:
        sui_line(g, X(9), Y(5.5f), X(15.5f), Y(12), 2.4f * u, c, a);
        sui_line(g, X(15.5f), Y(12), X(9), Y(18.5f), 2.4f * u, c, a);
        break;
    case SUI_IC_CHEVRON_L:
        sui_line(g, X(15), Y(5.5f), X(8.5f), Y(12), 2.4f * u, c, a);
        sui_line(g, X(8.5f), Y(12), X(15), Y(18.5f), 2.4f * u, c, a);
        break;
    case SUI_IC_MINUS:
        sui_line(g, X(5), Y(12), X(19), Y(12), 2.4f * u, c, a);
        break;
    case SUI_IC_SPEAKER:
        sui_rrect(g, X(3.5f), Y(9), 4.5f * u, 6 * u, 1.f * u, c, a);
        sui_tri(g, X(6.5f), Y(12), X(13), Y(4.5f), X(13), Y(19.5f), c, a);
        sui_arc(g, X(13), Y(12), 4.5f * u, 2.0f * u, -0.9f, 0.9f, c, a);
        sui_arc(g, X(13), Y(12), 8.f * u, 2.0f * u, -0.9f, 0.9f, c, a);
        break;
    case SUI_IC_MUTE:                                       // speaker with a slash: quiet mode
        sui_rrect(g, X(3.5f), Y(9), 4.5f * u, 6 * u, 1.f * u, c, a);
        sui_tri(g, X(6.5f), Y(12), X(13), Y(4.5f), X(13), Y(19.5f), c, a);
        sui_line(g, X(3), Y(3), X(21), Y(21), 2.4f * u, c, a);
        break;
    }
#undef X
#undef Y
}
