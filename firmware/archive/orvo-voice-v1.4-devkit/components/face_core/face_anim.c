// face_anim.c -- procedural animation of Orvo's six robot faces.
// Every frame the animator emits a small list of vector primitives (face_scene_t);
// face_render.c rasterizes only what changed.  Geometry follows the final face
// generator (tools/faces_src/generate_v3.py + faces/final/generate_final.py).
#include <math.h>
#include <string.h>
#include "face_core.h"
#include "can_sprite.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define TAU 6.28318530718f

#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define C_SEAFOAM RGB565(0x8F, 0xCF, 0xB8)
#define C_INK RGB565(0x1A, 0x22, 0x1F)
#define C_SILVER RGB565(0xD5, 0xDD, 0xE6)
#define C_SILVER_DK RGB565(0x8B, 0x97, 0xA3)
#define C_BLUE RGB565(0x00, 0x2E, 0x7A)

// layout (800x480), matches the final designs
#define CX 400.f
#define CY 240.f
#define EYE_Y 198.f
#define EYE_DX 118.f
#define OVAL_RX 52.f
#define OVAL_RY 70.f
#define MOUTH_Y 360.f
// neutral "bar" pose every expression passes through during a transition
#define NEU_EY (EYE_Y + 10.f)
#define NEU_HW 58.f
#define NEU_TH 16.f
#define NEU_MW 120.f

#define OUT_DUR 0.16f
#define CAN_TILT (-24.f)

static const char *k_names[EXPR_COUNT] = {"happy", "fierce", "sleepy", "talking", "drinking", "thinking",
                                              "listening", "confused"};
const char *face_expr_name(face_expr_t e) { return (e >= 0 && e < EXPR_COUNT) ? k_names[e] : "?"; }

/* ------------------------------------------------------------------ math helpers */
static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float ease_out_cubic(float t) { t = clamp01(t); float u = 1.f - t; return 1.f - u * u * u; }
static inline float ease_in_out(float t) { t = clamp01(t); return t * t * (3.f - 2.f * t); }
static inline float ease_out_back(float t, float s)
{
    t = clamp01(t) - 1.f;
    return 1.f + t * t * ((s + 1.f) * t + s);
}
static inline float smooth(float e0, float e1, float x) { return ease_in_out((x - e0) / (e1 - e0)); }
static inline float pulse(float u) { return (u <= 0.f || u >= 1.f) ? 0.f : sinf((float)M_PI * u); }

static uint32_t rng_next(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}
static float frand(uint32_t *s, float lo, float hi) { return lo + (hi - lo) * ((rng_next(s) >> 8) * (1.f / 16777216.f)); }

/* ------------------------------------------------------------------ scene helpers */
static face_prim_t *prim_new(face_scene_t *s, prim_kind_t k, uint16_t color, float alpha01)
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

static face_prim_t *ellipse(face_scene_t *s, float cx, float cy, float rx, float ry, float alpha)
{
    face_prim_t *p = prim_new(s, PRIM_ELLIPSE, C_INK, alpha);
    p->cx = q(cx); p->cy = q(cy); p->rx = q(fmaxf(rx, 0.f)); p->ry = q(fmaxf(ry, 0.f));
    return p;
}

// keep the side of line (x1,y1)-(x2,y2) that contains (kx,ky)
static void ellipse_cut(face_prim_t *p, float x1, float y1, float x2, float y2, float kx, float ky)
{
    float nx = -(y2 - y1), ny = x2 - x1, L = sqrtf(nx * nx + ny * ny);
    if (L < 1e-4f) return;
    nx /= L; ny /= L;
    float c = nx * x1 + ny * y1;
    if (nx * kx + ny * ky > c) { nx = -nx; ny = -ny; c = -c; }
    p->has_cut = 1; p->cut_nx = q(nx * 64.f) / 64.f; p->cut_ny = q(ny * 64.f) / 64.f; p->cut_c = q(c);
}

static face_prim_t *stroke(face_scene_t *s, const float (*pts)[2], int n, float width, uint16_t color, float alpha)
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

static face_prim_t *cubic_stroke(face_scene_t *s, float x0, float y0, float x1, float y1, float x2, float y2,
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

static void rot_pt(float *x, float *y, float ox, float oy, float deg)
{
    float a = deg * (float)M_PI / 180.f, c = cosf(a), s = sinf(a);
    float dx = *x - ox, dy = *y - oy;
    *x = ox + dx * c - dy * s;
    *y = oy + dx * s + dy * c;
}

// rotate + translate prims [from, s->count) (strokes/polygons/uncut ellipses)
static void xform_range(face_scene_t *s, int from, float ox, float oy, float deg, float tx, float ty)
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
static face_prim_t *capsule(face_scene_t *s, float cx, float cy, float rx, float ry, float rot, float alpha)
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
static float blink_factor(const face_anim_t *a)
{
    float bt = a->now - a->blink_t0;
    float f = 1.f;
    const float D = 0.17f;
    if (bt >= 0.f && bt < D) f = 1.f - 0.9f * pulse(bt / D);
    if (a->blink_double && bt >= 0.26f && bt < 0.26f + D) f = 1.f - 0.9f * pulse((bt - 0.26f) / D);
    return f;
}

// oval eye that opens out of the neutral bar (o = 0..1+)
static face_prim_t *oval_eye(face_scene_t *s, int side, float ex, float ey, float rx, float ry, float o, float blink)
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
static void mouth_curve(face_scene_t *s, float cx, float y_end, float y_ctrl, float w, float ctrl_frac, float th,
                        float o, float alpha)
{
    float oc = clamp01(o);
    float x = lerpf(CX, cx, oc);
    float ye = lerpf(MOUTH_Y, y_end, o), yc = lerpf(MOUTH_Y, y_ctrl, o);
    float hw = lerpf(NEU_MW, w, o) * 0.5f;
    float t = lerpf(NEU_TH, th, oc);
    cubic_stroke(s, x - hw, ye, x - hw * ctrl_frac, yc, x + hw * ctrl_frac, yc, x + hw, ye, t, alpha);
}

static void smile(face_scene_t *s, float cx, float cy, float w, float dip, float th, float o, float alpha)
{
    mouth_curve(s, cx, cy, cy + dip, w, 0.38f, th, o, alpha);
}

static void open_d_mouth(face_scene_t *s, float cx, float cy, float w, float h, float alpha)
{
    float hw = w * 0.5f, pts[34][2];
    float lx = cx - hw, ly = cy - 8, rx = cx + hw, ry = cy - 8;
    int n = cubic_pts(pts, 12, lx, ly, cx - hw * 0.25f, cy - 18, cx + hw * 0.25f, cy - 18, rx, ry);
    float tmp[21][2];
    cubic_pts(tmp, 20, rx, ry, cx + hw * 0.55f, cy + h * 0.88f, cx - hw * 0.55f, cy + h * 0.88f, lx, ly);
    for (int i = 1; i < 20; i++) { pts[n][0] = tmp[i][0]; pts[n][1] = tmp[i][1]; n++; }
    polygon(s, (const float (*)[2])pts, n, C_INK, alpha);
}

static void letter_z(face_scene_t *s, float x, float y, float size, float rot, float th, float alpha)
{
    float hw = size * 0.48f, hh = size * 0.52f;
    float p[4][2] = {{x - hw, y - hh}, {x + hw, y - hh}, {x - hw, y + hh}, {x + hw, y + hh}};
    for (int i = 0; i < 4; i++) rot_pt(&p[i][0], &p[i][1], x, y, rot);
    stroke(s, (const float (*)[2])p, 4, th, C_INK, alpha);
}

static void sparkle(face_scene_t *s, float x, float y, float r, float rot, float alpha)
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

static void motion_arcs(face_scene_t *s, float cx, float cy, float r, int n, float sw, float span, float start, float alpha)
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

static float intro_open(face_expr_t e, float t)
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

static void build_happy(const face_anim_t *a, face_scene_t *s, float t, float o)
{
    float oc = clamp01(o);
    float bob = sinf(TAU * 1.2f * t) * 5.f * oc;
    float sway = sinf(TAU * 0.6f * t) * 4.f * oc;
    float p = pulse((a->now - a->happy_pulse_t0) / 0.45f);   // happy squint pulse
    for (int side = -1; side <= 1; side += 2) {
        float ex = lerpf(CX + side * EYE_DX, CX + side * EYE_DX + sway, oc);
        float yb_full = EYE_Y + 16.f - p * 6.f + bob;
        float h_full = 66.f + 4.f * sinf(TAU * 1.2f * t + side * 0.6f) + p * 16.f;
        float hw = lerpf(NEU_HW, 68.f + p * 6.f, o);
        float yb = lerpf(NEU_EY, yb_full, oc), h = h_full * o;
        float th = lerpf(NEU_TH, 18.f, oc);
        cubic_stroke(s, ex - hw, yb, ex - 18.f, yb - h, ex + 18.f, yb - h, ex + hw, yb, th, 1.f);
    }
    float w = 270.f + 12.f * sinf(TAU * 0.6f * t) + p * 34.f;
    float dip = 50.f + p * 12.f + 2.f * sinf(TAU * 1.2f * t);
    smile(s, CX + sway, MOUTH_Y + bob * 0.6f, w, dip, 17.f, o, 1.f);
}

static void build_fierce(const face_anim_t *a, face_scene_t *s, float t, float o)
{
    float oc = clamp01(o);
    float b = blink_factor(a);
    float sh_u = (a->now - a->fierce_shake_t0) / 0.45f;
    float burst = (sh_u >= 0.f && sh_u < 1.f) ? (1.f - sh_u) : 0.f;
    float tx = (1.0f * sinf(TAU * 13.f * t) + 5.f * burst * sinf(TAU * 28.f * t)) * oc;
    float ty = (0.7f * sinf(TAU * 17.f * t + 1.f) + 1.5f * burst * sinf(TAU * 23.f * t)) * oc;
    float k = 0.5f + 0.5f * sinf(TAU * 0.35f * t);           // frown tightening (slow)
    k = fmaxf(k, burst > 0.f ? 0.6f + 0.4f * burst : 0.f);
    float cut = ease_out_cubic((t - 0.1f) / 0.2f);           // angled tops slam in after the snap
    for (int side = -1; side <= 1; side += 2) {
        float ex = CX + side * EYE_DX + tx, ey = EYE_Y + ty;
        face_prim_t *p = oval_eye(s, side, ex, ey, OVAL_RX, OVAL_RY, o, b);
        float ery = p->ry, ecy = p->cy, erx = p->rx;
        float sc = ery / OVAL_RY;
        float x_out = p->cx + side * (erx + 14.f), x_in = p->cx - side * (erx + 14.f);
        float y_top = ecy - ery - 6.f;
        float y_out = lerpf(y_top, ecy - ery + 8.f * sc, cut * oc);
        float y_in = lerpf(y_top, ecy - ery + (44.f + 8.f * k) * sc, cut * oc);
        ellipse_cut(p, x_out, y_out, x_in, y_in, p->cx, ecy + ery);
    }
    float w = 190.f - 24.f * k, dip = 12.f + 10.f * k;
    mouth_curve(s, CX + tx * 0.6f, MOUTH_Y + 6.f + ty, MOUTH_Y - dip + ty, w, 0.4f, 17.f + 2.f * k, o, 1.f);
}

static void build_sleepy(const face_anim_t *a, face_scene_t *s, float t, float o)
{
    float oc = clamp01(o);
    float br = sinf(TAU * t / 4.2f);
    float nu = (a->now - a->sleepy_nod_t0) / 1.8f;
    float nod = (nu > 0.f && nu < 1.f) ? powf(sinf((float)M_PI * nu), 1.5f) : 0.f;
    if (nu > 0.62f && nu < 1.f) nod *= 1.f - 0.25f * sinf((float)M_PI * (nu - 0.62f) / 0.38f); // little jolt awake
    float tilt = (6.f + 2.5f * br + 5.f * nod) * oc;
    float dy = (3.f * sinf(TAU * t / 4.2f + 1.f) + 14.f * nod) * oc;
    int from = s->count;
    const float lid_ey[2] = {EYE_Y + 2.f, EYE_Y + 16.f};
    const float lid_dip[2] = {42.f, 46.f};
    for (int i = 0; i < 2; i++) {
        int side = i ? 1 : -1;
        float ex = CX + side * EYE_DX, hw = lerpf(NEU_HW, 70.f, oc);
        float ey = lid_ey[i], dip = lid_dip[i] + 3.f * br + 4.f * nod;
        float ye = lerpf(NEU_EY, ey - 10.f, o), yc = lerpf(NEU_EY, ey + dip, o);
        cubic_stroke(s, ex - hw, ye, ex - hw * 0.28f, yc, ex + hw * 0.28f, yc, ex + hw, ye,
                     lerpf(NEU_TH, 22.f, oc), 1.f);
    }
    smile(s, CX + 4.f, MOUTH_Y - 6.f, 150.f - 10.f * nod, 18.f + 2.f * br, 16.f, o, 1.f);
    xform_range(s, from, CX, CY + 16.f, tilt, 0.f, dy);
    // rising Z trail (world space, like the final design)
    const float P = 1.1f, L = 3.6f, T0 = 0.45f;
    float tt = t - T0;
    if (tt > 0.f) {
        int k1 = (int)floorf(tt / P), k0 = (int)floorf((tt - L) / P) + 1;
        if (k0 < 0) k0 = 0;
        for (int k = k0; k <= k1; k++) {
            float age = tt - k * P, u = age / L;
            if (u < 0.f || u >= 1.f) continue;
            float x = 604.f + 166.f * u + 10.f * sinf(TAU * (u * 1.3f) + k);
            float y = 192.f - 162.f * u;
            float size = 18.f + 34.f * u, rot = 10.f + 16.f * u + 6.f * sinf(TAU * u + k * 0.7f);
            float al = u < 0.12f ? u / 0.12f : (u > 0.7f ? (1.f - u) / 0.3f : 1.f);
            letter_z(s, x, y, size, rot, fmaxf(7.f, size * 0.23f), al * oc);
        }
    }
}

static void talk_mouth(face_scene_t *s, float cx, float cy, float m, float o)
{
    // m: 0 closed (smile line) .. 0.5 mid .. 1 wide open
    float sm = smooth(0.06f, 0.2f, m);
    if (sm < 1.f) smile(s, cx, cy, 220.f, 20.f, 16.f, o, 1.f - sm);
    if (sm > 0.f) open_d_mouth(s, cx, cy, lerpf(190.f, 262.f, m), lerpf(30.f, 118.f, m), sm * clamp01(o));
}

static void build_talking(const face_anim_t *a, face_scene_t *s, float t, float o)
{
    float oc = clamp01(o);
    float m = clamp01(a->talk_m) * smooth(0.2f, 0.45f, t);   // start talking once the eyes are open
    float b = blink_factor(a);
    float bob = -3.f * m * oc + 1.5f * sinf(TAU * 0.8f * t) * oc;
    for (int side = -1; side <= 1; side += 2)
        oval_eye(s, side, CX + side * EYE_DX, EYE_Y + bob, OVAL_RX, OVAL_RY + 3.f * m, o, b);
    talk_mouth(s, CX, MOUTH_Y + bob * 0.5f, m, o);
}

static void can_hole_world(float cx, float cy, float tilt, float *hx, float *hy)
{
    float x = cx + (CAN_SPRITE_HOLE_X - CAN_SPRITE_ANCHOR_X), y = cy + (CAN_SPRITE_HOLE_Y - CAN_SPRITE_ANCHOR_Y);
    rot_pt(&x, &y, cx, cy, tilt);
    *hx = x; *hy = y;
}

static void build_drinking(const face_anim_t *a, face_scene_t *s, float t, float o, bool outro)
{
    const float FCX = 300.f;
    float oc = clamp01(o);
    // intro timeline
    float can_in = outro ? 1.f : ease_out_back((t - 0.15f) / 0.75f, 1.2f);
    float can_away = outro ? (1.f - oc) : 0.f;
    // loop after intro: 2 sips (1.2 s each) then 1.6 s energized
    float e = 0.f, sipq = -1.f, pop = 0.f, v = 0.f;
    if (t > 1.1f) {
        float u = fmodf(t - 1.1f, 4.0f);
        if (u < 2.4f) {
            float sp = fmodf(u, 1.2f) / 1.2f;
            if (sp < 0.6f) { e = sinf((float)M_PI * sp / 0.6f); sipq = sp / 0.6f; }
        } else {
            v = (u - 2.4f) / 1.6f;
            pop = ease_out_back(v / 0.25f, 3.f) * (1.f - smooth(0.72f, 1.f, v));
        }
    }
    float b = pop > 0.05f ? 1.f : blink_factor(a);
    float vib = 2.5f * sinf(TAU * 22.f * t) * pop;
    for (int side = -1; side <= 1; side += 2) {
        float rx = OVAL_RX + 8.f * pop, ry = (OVAL_RY + 16.f * pop) * (1.f - 0.1f * e);
        oval_eye(s, side, FCX + side * EYE_DX + vib, EYE_Y - 4.f * pop, rx, ry, o, b);
    }
    // mouth: neutral line morphs into the sip "o"
    float mx = 346.f, my = 356.f;
    float mo = smooth(0.25f, 0.6f, t) * oc;
    if (mo < 1.f) mouth_curve(s, mx, my, my, 60.f, 0.38f, 16.f, o * 0.9f, 1.f - mo);
    if (mo > 0.f) ellipse(s, lerpf(CX, mx, mo) + vib * 0.5f, my, (36.f - 6.f * e) * mo, (26.f - 7.f * e) * mo, 1.f);
    // can
    float ccx = 618.f + 380.f * (1.f - can_in) + 420.f * can_away - 4.f * e;
    float ccy = 296.f + 90.f * (1.f - can_in) + 60.f * can_away - 2.f * e;
    float tilt = lerpf(-2.f, CAN_TILT, can_in);
    // snap to the renderer's pre-rotated cache (2 deg steps, whole pixels) -> fast blit
    tilt = FACE_CAN_ANGLE_STEP * floorf(tilt / FACE_CAN_ANGLE_STEP + 0.5f);
    if (tilt > 0.f) tilt = 0.f;
    if (tilt < -(FACE_CAN_ANGLES - 1) * FACE_CAN_ANGLE_STEP) tilt = -(FACE_CAN_ANGLES - 1) * FACE_CAN_ANGLE_STEP;
    ccx = floorf(ccx + 0.5f); ccy = floorf(ccy + 0.5f);
    if (ccx < FACE_W + 260.f) {
        face_prim_t *cp = prim_new(s, PRIM_SPRITE, 0, 1.f);
        cp->cx = ccx; cp->cy = ccy; cp->angle_deg = tilt;
    }
    // straw from the can's hole down to the mouth
    float straw_a = smooth(0.85f, 1.0f, can_in) * (1.f - can_away) * mo;
    if (straw_a > 0.f) {
        float hx, hy;
        can_hole_world(ccx, ccy, tilt, &hx, &hy);
        float m0x = mx + 16.f, m0y = my;
        float midx = mx + (hx - mx) * 0.46f, midy = my - 12.f + 2.f * e;
        float pts[3][2] = {{m0x, m0y}, {midx, midy}, {hx, hy}};
        stroke(s, (const float (*)[2])pts, 3, 12.f, C_SILVER_DK, straw_a);
        stroke(s, (const float (*)[2])pts, 3, 8.f, C_SILVER, straw_a);
        if (sipq >= 0.f) {
            // a gulp of blue travels down the straw (hole -> mouth)
            float l1 = hypotf(hx - midx, hy - midy), l2 = hypotf(midx - m0x, midy - m0y), Lt = l1 + l2;
            float d0 = fmaxf(0.f, sipq * Lt - 26.f), d1 = fminf(Lt, sipq * Lt);
            float seg[3][2];
            int n = 0;
#define STRAW_AT(d, X, Y) do { if ((d) <= l1) { float f_ = (d) / l1; X = lerpf(hx, midx, f_); Y = lerpf(hy, midy, f_); } \
                               else { float f_ = ((d) - l1) / l2; X = lerpf(midx, m0x, f_); Y = lerpf(midy, m0y, f_); } } while (0)
            STRAW_AT(d0, seg[n][0], seg[n][1]); n++;
            if (d0 < l1 && d1 > l1) { seg[n][0] = midx; seg[n][1] = midy; n++; }
            STRAW_AT(d1, seg[n][0], seg[n][1]); n++;
#undef STRAW_AT
            stroke(s, (const float (*)[2])seg, n, 5.f, C_BLUE, straw_a * pulse(sipq * 0.999f + 0.0005f) * 1.6f);
        }
    }
    // energized sparkles
    if (pop > 0.01f) {
        const float sx[4] = {FCX - EYE_DX - 92.f, FCX - EYE_DX - 40.f, FCX + EYE_DX + 74.f, FCX + 10.f};
        const float sy[4] = {EYE_Y - 70.f, EYE_Y - 118.f, EYE_Y - 104.f, EYE_Y - 140.f};
        const float sr[4] = {22.f, 15.f, 20.f, 13.f};
        for (int i = 0; i < 4; i++) {
            float st = clamp01((v - 0.04f * i) / 0.22f);
            float sc = ease_out_back(st, 2.5f) * (1.f - smooth(0.7f, 1.f, v));
            sparkle(s, sx[i], sy[i], sr[i] * sc, 45.f * v * (i & 1 ? -1.f : 1.f) * 2.f, oc);
        }
    }
}

static void build_thinking(const face_anim_t *a, face_scene_t *s, float t, float o, bool outro)
{
    float oc = clamp01(o);
    float b = blink_factor(a);
    float gx = a->think_gx, gy = a->think_gy;
    // squint twitch
    float tu = (a->now - a->think_twitch_t0) / 0.32f, tw = 1.f;
    if (tu >= 0.f && tu < 0.5f) tw = 1.f - 0.45f * sinf((float)M_PI * tu * 2.f);
    else if (tu >= 0.5f && tu < 1.f) tw = 1.f + 0.18f * sinf((float)M_PI * (tu - 0.5f) * 2.f);
    oval_eye(s, -1, CX - EYE_DX + 16.f + gx, EYE_Y - 22.f + gy, 50.f, 76.f, o, b);
    oval_eye(s, 1, CX + EYE_DX + 24.f + gx * 0.6f, EYE_Y - 6.f + gy * 0.5f, 58.f, 28.f * tw, o, 1.f);
    // tapping rhythm: 3 taps (0.34 s) then a pause; group period 2.0 s
    float hand_in = outro ? 1.f : ease_out_cubic((t - 0.12f) / 0.5f);
    float tg = t - 0.62f, lift = 0.f, since_hit = 99.f;
    if (tg > 0.f) {
        float g = fmodf(tg, 2.0f);
        if (g < 1.02f) {
            float tp = fmodf(g, 0.34f) / 0.34f;
            lift = sinf((float)M_PI * tp);
            since_hit = fmodf(g, 0.34f);
        } else {
            since_hit = g - 1.02f;
        }
    }
    // pucker mouth (wiggles with the taps)
    float mo = smooth(0.0f, 0.8f, o);
    if (mo < 1.f) smile(s, CX + 22.f * mo, lerpf(MOUTH_Y, 322.f, mo), lerpf(NEU_MW, 30.f, mo), 0.f, 16.f, 1.f, 1.f - mo);
    if (mo > 0.f) ellipse(s, CX + 22.f + 1.5f * lift, 322.f - 1.f * lift, (24.f + 1.5f * sinf(TAU * 0.9f * t)) * mo,
                          (28.f - 2.f * lift) * mo, 1.f);
    // hand group
    int from = s->count;
    float arm[2][2] = {{480.f, 530.f}, {450.f, 500.f}};
    stroke(s, (const float (*)[2])arm, 2, 36.f, C_INK, 1.f);
    ellipse(s, 428.f, 478.f, 42.f, 46.f, 1.f);
    int fstart = s->count;
    capsule(s, 440.f, 418.f, 16.f, 38.f, 10.f, 1.f);
    xform_range(s, fstart, 436.f, 452.f, -14.f * lift, 0.f, 0.f);  // finger lifts off the chin
    capsule(s, 400.f, 462.f, 14.f, 20.f, -32.f, 1.f);
    capsule(s, 388.f, 478.f, 13.f, 16.f, -44.f, 1.f);
    capsule(s, 468.f, 474.f, 15.f, 22.f, 58.f, 1.f);
    float hand_dy = 230.f * (1.f - hand_in) + (outro ? 230.f * (1.f - oc) : 0.f) + 3.f * lift;
    xform_range(s, from, 0.f, 0.f, 0.f, 0.f, hand_dy);
    // tap motion lines right after each contact
    float arc_a = (since_hit < 0.22f) ? (1.f - since_hit / 0.22f) : 0.f;
    if (arc_a > 0.f && hand_in > 0.95f) motion_arcs(s, 478.f, 372.f + hand_dy, 16.f, 2, 5.f, 38.f, -28.f, arc_a * oc);
}


/* ------------------------------------------------------------------ voice faces */
// circular arc stroke, angles in degrees (0 = +x, clockwise because y grows down)
static void arc_stroke(face_scene_t *s, float cx, float cy, float r, float a0, float a1, float w, float alpha)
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

// Wake word heard / listening: tall alert eyes, attentive little smile and ")))" sound-wave
// "ears" on both sides whose size and opacity follow the microphone level.
static void build_listening(const face_anim_t *a, face_scene_t *s, float t, float o)
{
    float oc = clamp01(o);
    float m = clamp01(a->listen_m);
    float b = blink_factor(a);
    float pop = pulse((a->now - a->listen_pop_t0) / 0.35f);       // re-trigger "alert pop"
    float lift = (-8.f - 6.f * m - 6.f * pop) * oc;
    for (int side = -1; side <= 1; side += 2) {
        float rx = 44.f + 4.f * pop;
        float ry = 88.f + 10.f * m + 10.f * pop + 2.f * sinf(TAU * 1.6f * t + side);
        oval_eye(s, side, CX + side * (EYE_DX + 4.f), EYE_Y + lift, rx, ry, o, b);
    }
    smile(s, CX, MOUTH_Y - 6.f + lift * 0.3f, 96.f + 30.f * m, 18.f + 10.f * m, 15.f, o, 1.f);
    // sound-wave ears: 3 arcs per side. A slow outward ripple keeps them alive when quiet;
    // loud input lights all three and pushes them outward.
    float ear_in = smooth(0.12f, 0.4f, t) * oc;
    for (int side = -1; side <= 1; side += 2) {
        float ex = CX + side * 232.f, ey = EYE_Y + 20.f + lift * 0.5f;
        float base = side > 0 ? 0.f : 180.f;
        for (int i = 0; i < 3; i++) {
            float ripple = 0.5f + 0.5f * sinf(TAU * (1.1f * t) - i * 1.4f);
            float lit = clamp01(m * 3.2f - i * 0.9f);
            float alpha = (0.16f + 0.22f * ripple + 0.62f * lit) * ear_in;
            float r = 34.f + i * 24.f + 10.f * m;
            float span = 26.f + 8.f * i + 10.f * lit;
            arc_stroke(s, ex, ey, r, base - span, base + span, 11.f - 2.f * i, alpha);
        }
    }
}

// Error / didn't understand: lopsided eyes (one squints with a slanted lid), squiggle mouth,
// a "no-no" head shake and a little question mark.
static void build_confused(const face_anim_t *a, face_scene_t *s, float t, float o)
{
    float oc = clamp01(o);
    float b = blink_factor(a);
    float su = a->now - a->confused_shake_t0;
    float shake = (su >= 0.f && su < 0.9f) ? sinf(TAU * 5.5f * su) * expf(-3.2f * su) : 0.f;
    float tx = 16.f * shake * oc, tilt = 3.f * shake * oc + 4.f * oc;
    int from = s->count;
    // left eye: wide open
    oval_eye(s, -1, CX - EYE_DX, EYE_Y - 6.f, OVAL_RX, OVAL_RY + 4.f, o, b);
    // right eye: squinting, slanted lid (skeptical)
    face_prim_t *p = oval_eye(s, 1, CX + EYE_DX, EYE_Y + 10.f, OVAL_RX, OVAL_RY * 0.62f, o, b);
    {
        float ery = p->ry, ecy = p->cy, erx = p->rx;
        float k = smooth(0.08f, 0.3f, t) * oc;
        float x_in = p->cx - (erx + 14.f), x_out = p->cx + (erx + 14.f);
        float y_top = ecy - ery - 6.f;
        float y_in = lerpf(y_top, ecy - ery * 0.40f, k);
        float y_out = lerpf(y_top, ecy - ery * 0.95f, k);
        ellipse_cut(p, x_in, y_in, x_out, y_out, p->cx, ecy + ery);
    }
    // raised brow over the open eye
    {
        float bx = CX - EYE_DX, by = EYE_Y - 6.f - (OVAL_RY + 4.f) - 26.f - 4.f * sinf(TAU * 0.7f * t);
        cubic_stroke(s, bx - 46.f, by + 14.f, bx - 20.f, by - 10.f, bx + 20.f, by - 10.f, bx + 46.f, by + 2.f,
                     13.f, smooth(0.1f, 0.35f, t) * oc);
    }
    // squiggle mouth (flat neutral line -> wave)
    {
        float pts[21][2], w = lerpf(NEU_MW, 150.f, oc), amp = 9.f * oc;
        float ph = TAU * 0.9f * t;
        for (int i = 0; i <= 20; i++) {
            float u = (float)i / 20.f;
            pts[i][0] = CX - w * 0.5f + w * u;
            pts[i][1] = MOUTH_Y + 4.f * oc + amp * sinf(u * TAU * 1.5f + ph) + 6.f * oc * (u - 0.5f);
        }
        stroke(s, (const float (*)[2])pts, 21, lerpf(NEU_TH, 15.f, oc), C_INK, 1.f);
    }
    xform_range(s, from, CX, CY + 60.f, tilt, tx, 0.f);
    // question mark (outside the head shake), fades in after the snap
    float qa = smooth(0.25f, 0.5f, t) * oc;
    if (qa > 0.01f) {
        float qx = CX + 262.f, qy = 112.f + 5.f * sinf(TAU * 0.8f * t), r = 24.f;
        float hook[13][2];
        for (int k = 0; k <= 9; k++) {                       // top arc of the "?"
            float ang = (200.f + 250.f * k / 9.f) * (float)M_PI / 180.f;
            hook[k][0] = qx + r * cosf(ang);
            hook[k][1] = qy + r * sinf(ang);
        }
        hook[10][0] = qx + 2.f;  hook[10][1] = qy + r + 6.f;
        hook[11][0] = qx;        hook[11][1] = qy + r + 20.f;
        stroke(s, (const float (*)[2])hook, 12, 11.f, C_INK, qa);
        ellipse(s, qx, qy + r + 42.f, 7.5f, 7.5f, qa);
    }
}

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
    case EXPR_TALKING: {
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
        break;
    }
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
}
