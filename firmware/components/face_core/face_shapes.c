// face_shapes.c -- primitive builders shared by the expressions (eyes, mouths, strokes, sparkles).
#include "face_anim_priv.h"

/* ------------------------------------------------------------------ scene helpers */
face_prim_t *prim_new(face_scene_t *s, prim_kind_t k, uint16_t color, float alpha01)
{
    static face_prim_t dummy;
    if (s->count >= SCENE_MAX_PRIMS) { memset(&dummy, 0, sizeof(dummy)); return &dummy; }
    face_prim_t *p = &s->prims[s->count++];
    memset(p, 0, sizeof(*p));
    p->kind = (uint8_t)k;
    p->color = color;
    int a = (int)(clamp01(alpha01) * 255.f + 0.5f);
    p->alpha = (uint8_t)a;
    return p;
}

// round to 1/16 px so identical poses compare equal (memcmp dirty tracking)
static inline float q(float v) { return floorf(v * 16.f + 0.5f) / 16.f; }

face_prim_t *ellipse(face_scene_t *s, float cx, float cy, float rx, float ry, float alpha)
{
    face_prim_t *p = prim_new(s, PRIM_ELLIPSE, C_INK, alpha);
    p->cx = q(cx); p->cy = q(cy); p->rx = q(fmaxf(rx, 0.f)); p->ry = q(fmaxf(ry, 0.f));
    return p;
}

// keep the side of line (x1,y1)-(x2,y2) that contains (kx,ky)
void ellipse_cut(face_prim_t *p, float x1, float y1, float x2, float y2, float kx, float ky)
{
    float nx = -(y2 - y1), ny = x2 - x1, L = sqrtf(nx * nx + ny * ny);
    if (L < 1e-4f) return;
    nx /= L; ny /= L;
    float c = nx * x1 + ny * y1;
    if (nx * kx + ny * ky > c) { nx = -nx; ny = -ny; c = -c; }
    p->has_cut = 1; p->cut_nx = q(nx * 64.f) / 64.f; p->cut_ny = q(ny * 64.f) / 64.f; p->cut_c = q(c);
}

face_prim_t *stroke(face_scene_t *s, const float (*pts)[2], int n, float width, uint16_t color, float alpha)
{
    face_prim_t *p = prim_new(s, PRIM_STROKE, color, alpha);
    if (n > PRIM_MAX_PTS) n = PRIM_MAX_PTS;
    p->npts = (uint16_t)n;
    p->width = q(width);
    for (int i = 0; i < n; i++) { p->pts[i][0] = q(pts[i][0]); p->pts[i][1] = q(pts[i][1]); }
    return p;
}

static int cubic_pts(float (*out)[2], int n, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3)
{
    for (int i = 0; i <= n; i++) {
        float t = (float)i / n, u = 1.f - t;
        out[i][0] = u * u * u * x0 + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t * x3;
        out[i][1] = u * u * u * y0 + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y3;
    }
    return n + 1;
}

face_prim_t *cubic_stroke(face_scene_t *s, float x0, float y0, float x1, float y1, float x2, float y2,
                                 float x3, float y3, float width, float alpha)
{
    float pts[25][2];
    int n = cubic_pts(pts, 24, x0, y0, x1, y1, x2, y2, x3, y3);
    return stroke(s, (const float (*)[2])pts, n, width, C_INK, alpha);
}

static face_prim_t *polygon(face_scene_t *s, const float (*pts)[2], int n, uint16_t color, float alpha)
{
    face_prim_t *p = prim_new(s, PRIM_POLYGON, color, alpha);
    if (n > PRIM_MAX_PTS) n = PRIM_MAX_PTS;
    p->npts = (uint16_t)n;
    for (int i = 0; i < n; i++) { p->pts[i][0] = q(pts[i][0]); p->pts[i][1] = q(pts[i][1]); }
    return p;
}

void rot_pt(float *x, float *y, float ox, float oy, float deg)
{
    float a = deg * (float)M_PI / 180.f, c = cosf(a), s = sinf(a);
    float dx = *x - ox, dy = *y - oy;
    *x = ox + dx * c - dy * s;
    *y = oy + dx * s + dy * c;
}

// rotate + translate prims [from, s->count) (strokes/polygons/uncut ellipses)
void xform_range(face_scene_t *s, int from, float ox, float oy, float deg, float tx, float ty)
{
    for (int i = from; i < s->count; i++) {
        face_prim_t *p = &s->prims[i];
        if (p->kind == PRIM_ELLIPSE || p->kind == PRIM_SPRITE) {
            if (p->kind == PRIM_ELLIPSE && p->has_cut) {       // move the cut line with the ellipse
                float px = p->cut_nx * p->cut_c, py = p->cut_ny * p->cut_c, nx = p->cut_nx, ny = p->cut_ny;
                rot_pt(&px, &py, ox, oy, deg);
                rot_pt(&nx, &ny, 0.f, 0.f, deg);
                px += tx; py += ty;
                p->cut_nx = q(nx * 64.f) / 64.f; p->cut_ny = q(ny * 64.f) / 64.f;
                p->cut_c = q(p->cut_nx * px + p->cut_ny * py);
            }
            rot_pt(&p->cx, &p->cy, ox, oy, deg);
            p->cx = q(p->cx + tx); p->cy = q(p->cy + ty);
            if (p->kind == PRIM_ELLIPSE && p->rx != p->ry) p->angle_deg = q(p->angle_deg + deg);
        } else {
            for (int k = 0; k < p->npts; k++) {
                rot_pt(&p->pts[k][0], &p->pts[k][1], ox, oy, deg);
                p->pts[k][0] = q(p->pts[k][0] + tx); p->pts[k][1] = q(p->pts[k][1] + ty);
            }
        }
    }
}

// rounded "stadium" (capsule) like canvas.stadium(cx,cy,rx,ry,rotate)
face_prim_t *capsule(face_scene_t *s, float cx, float cy, float rx, float ry, float rot, float alpha)
{
    float r = fminf(rx, ry), hx = 0, hy = 0;
    if (ry >= rx) hy = ry - r; else hx = rx - r;
    float ax = cx - hx, ay = cy - hy, bx = cx + hx, by = cy + hy;
    rot_pt(&ax, &ay, cx, cy, rot);
    rot_pt(&bx, &by, cx, cy, rot);
    float pts[2][2] = {{ax, ay}, {bx, by}};
    return stroke(s, (const float (*)[2])pts, 2, 2.f * r, C_INK, alpha);
}

/* ------------------------------------------------------------------ shared face parts */
// blink factor 1 = open, ~0.1 = shut
float blink_factor(const face_anim_t *a)
{
    float bt = a->now - a->blink_t0;
    float f = 1.f;
    const float D = 0.17f;
    if (bt >= 0.f && bt < D) f = 1.f - 0.9f * pulse(bt / D);
    if (a->blink_double && bt >= 0.26f && bt < 0.26f + D) f = 1.f - 0.9f * pulse((bt - 0.26f) / D);
    return f;
}

// oval eye that opens out of the neutral bar (o = 0..1+)
face_prim_t *oval_eye(face_scene_t *s, int side, float ex, float ey, float rx, float ry, float o, float blink)
{
    float oc = fmaxf(o, 0.f);
    float x = lerpf(CX + side * EYE_DX, ex, clamp01(oc));
    float y = lerpf(NEU_EY, ey, clamp01(oc));
    float erx = lerpf(NEU_HW, rx, oc);
    float ery = lerpf(NEU_TH * 0.5f, ry, oc);
    float bry = fmaxf(NEU_TH * 0.5f, ery * blink);
    y += (ery - bry) * 0.35f;
    return ellipse(s, x, y, erx, bry, 1.f);
}

// generic mouth curve that morphs out of the neutral flat line
void mouth_curve(face_scene_t *s, float cx, float y_end, float y_ctrl, float w, float ctrl_frac, float th,
                        float o, float alpha)
{
    float oc = clamp01(o);
    float x = lerpf(CX, cx, oc);
    float ye = lerpf(MOUTH_Y, y_end, o), yc = lerpf(MOUTH_Y, y_ctrl, o);
    float hw = lerpf(NEU_MW, w, o) * 0.5f;
    float t = lerpf(NEU_TH, th, oc);
    cubic_stroke(s, x - hw, ye, x - hw * ctrl_frac, yc, x + hw * ctrl_frac, yc, x + hw, ye, t, alpha);
}

void smile(face_scene_t *s, float cx, float cy, float w, float dip, float th, float o, float alpha)
{
    mouth_curve(s, cx, cy, cy + dip, w, 0.38f, th, o, alpha);
}

void open_d_mouth(face_scene_t *s, float cx, float cy, float w, float h, float alpha)
{
    float hw = w * 0.5f, pts[34][2];
    float lx = cx - hw, ly = cy - 8, rx = cx + hw, ry = cy - 8;
    int n = cubic_pts(pts, 12, lx, ly, cx - hw * 0.25f, cy - 18, cx + hw * 0.25f, cy - 18, rx, ry);
    float tmp[21][2];
    cubic_pts(tmp, 20, rx, ry, cx + hw * 0.55f, cy + h * 0.88f, cx - hw * 0.55f, cy + h * 0.88f, lx, ly);
    for (int i = 1; i < 20; i++) { pts[n][0] = tmp[i][0]; pts[n][1] = tmp[i][1]; n++; }
    polygon(s, (const float (*)[2])pts, n, C_INK, alpha);
}

void letter_z(face_scene_t *s, float x, float y, float size, float rot, float th, float alpha)
{
    float hw = size * 0.48f, hh = size * 0.52f;
    float p[4][2] = {{x - hw, y - hh}, {x + hw, y - hh}, {x - hw, y + hh}, {x + hw, y + hh}};
    for (int i = 0; i < 4; i++) rot_pt(&p[i][0], &p[i][1], x, y, rot);
    stroke(s, (const float (*)[2])p, 4, th, C_INK, alpha);
}

void sparkle(face_scene_t *s, float x, float y, float r, float rot, float alpha)
{
    if (r < 1.f || alpha <= 0.f) return;
    float pts[8][2];
    for (int i = 0; i < 8; i++) {
        float rr = (i & 1) ? r * 0.3f : r;
        float ang = (rot + i * 45.f) * (float)M_PI / 180.f;
        pts[i][0] = x + rr * cosf(ang);
        pts[i][1] = y + rr * sinf(ang);
    }
    polygon(s, (const float (*)[2])pts, 8, C_INK, alpha);
}

void motion_arcs(face_scene_t *s, float cx, float cy, float r, int n, float sw, float span, float start, float alpha)
{
    for (int i = 0; i < n; i++) {
        float rr = r + i * 14, a0 = (start + i * 8) * (float)M_PI / 180.f, a1 = (start + span + i * 6) * (float)M_PI / 180.f;
        float pts[11][2];
        for (int k = 0; k <= 10; k++) {
            float ang = a0 + (a1 - a0) * k / 10.f;
            pts[k][0] = cx + rr * cosf(ang);
            pts[k][1] = cy + rr * sinf(ang);
        }
        stroke(s, (const float (*)[2])pts, 11, fmaxf(3.f, sw - i), C_INK, alpha);
    }
}

/* ------------------------------------------------------------------ expressions */
// o: open amount (0 = neutral bar pose, 1 = full pose; may overshoot during intros)

float intro_open(face_expr_t e, float t)
{
    switch (e) {
    case EXPR_FIERCE: return ease_out_back(t / 0.28f, 3.0f);
    case EXPR_HAPPY: return ease_out_back(t / 0.42f, 1.8f);
    case EXPR_SLEEPY: return ease_out_cubic(t / 0.6f);
    case EXPR_DRINKING: return ease_out_back(t / 0.4f, 1.4f);
    case EXPR_LISTENING: return ease_out_back(t / 0.30f, 2.6f);   // eyes "pop" tall
    case EXPR_CONFUSED: return ease_out_back(t / 0.34f, 2.0f);
    default: return ease_out_back(t / 0.36f, 1.5f);
    }
}

/* ------------------------------------------------------------------ voice faces */
// circular arc stroke, angles in degrees (0 = +x, clockwise because y grows down)
void arc_stroke(face_scene_t *s, float cx, float cy, float r, float a0, float a1, float w, float alpha)
{
    if (alpha <= 0.01f || r < 1.f) return;
    float pts[13][2];
    for (int k = 0; k <= 12; k++) {
        float ang = (a0 + (a1 - a0) * k / 12.f) * (float)M_PI / 180.f;
        pts[k][0] = cx + r * cosf(ang);
        pts[k][1] = cy + r * sinf(ang);
    }
    stroke(s, (const float (*)[2])pts, 13, w, C_INK, alpha);
}
