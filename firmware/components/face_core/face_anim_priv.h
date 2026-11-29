// face_anim_priv.h -- internals shared by the modules below
//   face_anim.c        face animator: expression state machine, timing, glances and per-frame primitive build.
//   face_shapes.c      primitive builders shared by the expressions (eyes, mouths, strokes, sparkles).
//   face_expr.c        one builder per expression (happy, fierce, sleepy, talking, drinking, thinking, listening, confused).
//   face_hud.c         the speaker / quiet-mode button drawn with the face.
#pragma once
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

#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define C_INK RGB565(0x1A, 0x22, 0x1F)

// layout (800x480), matches the final designs
#define CX 400.f
#define EYE_Y 198.f
#define EYE_DX 118.f
#define MOUTH_Y 360.f
// neutral "bar" pose every expression passes through during a transition
#define NEU_EY (EYE_Y + 10.f)
#define NEU_HW 58.f
#define NEU_TH 16.f
#define NEU_MW 120.f

// shared between the modules (were file-static before the split)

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
face_prim_t *prim_new(face_scene_t *s, prim_kind_t k, uint16_t color, float alpha01);
face_prim_t *ellipse(face_scene_t *s, float cx, float cy, float rx, float ry, float alpha);
void ellipse_cut(face_prim_t *p, float x1, float y1, float x2, float y2, float kx, float ky);
face_prim_t *stroke(face_scene_t *s, const float (*pts)[2], int n, float width, uint16_t color, float alpha);
face_prim_t *cubic_stroke(face_scene_t *s, float x0, float y0, float x1, float y1, float x2, float y2,
                                 float x3, float y3, float width, float alpha);
void rot_pt(float *x, float *y, float ox, float oy, float deg);
void xform_range(face_scene_t *s, int from, float ox, float oy, float deg, float tx, float ty);
face_prim_t *capsule(face_scene_t *s, float cx, float cy, float rx, float ry, float rot, float alpha);
float blink_factor(const face_anim_t *a);
face_prim_t *oval_eye(face_scene_t *s, int side, float ex, float ey, float rx, float ry, float o, float blink);
void mouth_curve(face_scene_t *s, float cx, float y_end, float y_ctrl, float w, float ctrl_frac, float th,
                        float o, float alpha);
void smile(face_scene_t *s, float cx, float cy, float w, float dip, float th, float o, float alpha);
void open_d_mouth(face_scene_t *s, float cx, float cy, float w, float h, float alpha);
void letter_z(face_scene_t *s, float x, float y, float size, float rot, float th, float alpha);
void sparkle(face_scene_t *s, float x, float y, float r, float rot, float alpha);
void motion_arcs(face_scene_t *s, float cx, float cy, float r, int n, float sw, float span, float start, float alpha);
float intro_open(face_expr_t e, float t);
void build_happy(const face_anim_t *a, face_scene_t *s, float t, float o);
void build_fierce(const face_anim_t *a, face_scene_t *s, float t, float o);
void build_sleepy(const face_anim_t *a, face_scene_t *s, float t, float o);
void build_talking(const face_anim_t *a, face_scene_t *s, float t, float o);
void build_drinking(const face_anim_t *a, face_scene_t *s, float t, float o, bool outro);
void build_thinking(const face_anim_t *a, face_scene_t *s, float t, float o, bool outro);
void arc_stroke(face_scene_t *s, float cx, float cy, float r, float a0, float a1, float w, float alpha);
void build_listening(const face_anim_t *a, face_scene_t *s, float t, float o);
void build_confused(const face_anim_t *a, face_scene_t *s, float t, float o);
void face_hud_build(const face_anim_t *a, face_scene_t *s);
