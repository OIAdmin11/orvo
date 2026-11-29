// face_hud.c -- the small round speaker button drawn with the face (one tap = quiet mode). Drawn as a few
// scene primitives, so the dirty-rect renderer only repaints it when it changes (no extra frame copies).
#include "face_anim_priv.h"

#define C_WHITE RGB565(0xFF, 0xFF, 0xFF)
#define C_QUIET RGB565(0xC8, 0x55, 0x3D)

void face_anim_set_hud(face_anim_t *a, face_hud_t hud, float x, float y, float r)
{
    a->hud = (uint8_t)hud;
    a->hud_x = x; a->hud_y = y; a->hud_r = r;
}

void face_hud_build(const face_anim_t *a, face_scene_t *s)
{
    if (a->hud == FACE_HUD_NONE) return;
    bool quiet = a->hud == FACE_HUD_QUIET;
    float x = a->hud_x, y = a->hud_y, k = a->hud_r / 26.f;      // glyph drawn for r = 26, scaled
    ellipse(s, x, y, a->hud_r, a->hud_r, quiet ? 0.92f : 0.42f)->color = quiet ? C_QUIET : C_WHITE;
    uint16_t ink = quiet ? C_WHITE : C_INK;
    float ox = x - 3.f * k;                                     // speaker: box + cone
    face_prim_t *p = prim_new(s, PRIM_POLYGON, ink, quiet ? 1.f : 0.75f);
    const float body[6][2] = {{-10, -5}, {-4, -5}, {4, -12}, {4, 12}, {-4, 5}, {-10, 5}};
    p->npts = 6;
    for (int i = 0; i < 6; i++) { p->pts[i][0] = ox + body[i][0] * k; p->pts[i][1] = y + body[i][1] * k; }
    if (quiet) {                                                // slashed: quiet mode is on
        const float sl[2][2] = {{x - 14.f * k, y - 14.f * k}, {x + 14.f * k, y + 14.f * k}};
        stroke(s, sl, 2, 4.f * k, C_WHITE, 1.f);
    } else {                                                    // two sound waves
        arc_stroke(s, ox + 6.f * k, y, 7.f * k, -50.f, 50.f, 3.f * k, 0.75f);
        arc_stroke(s, ox + 6.f * k, y, 13.f * k, -50.f, 50.f, 3.f * k, 0.75f);
    }
}
