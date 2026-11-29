// face_expr.c -- one builder per expression (happy, fierce, sleepy, talking, drinking, thinking, listening, confused).
#include "face_anim_priv.h"

#define TAU 6.28318530718f
#define C_SILVER RGB565(0xD5, 0xDD, 0xE6)
#define C_SILVER_DK RGB565(0x8B, 0x97, 0xA3)
#define C_BLUE RGB565(0x00, 0x2E, 0x7A)
#define CY 240.f
#define OVAL_RX 52.f
#define OVAL_RY 70.f
#define CAN_TILT (-24.f)

void build_happy(const face_anim_t *a, face_scene_t *s, float t, float o)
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

void build_fierce(const face_anim_t *a, face_scene_t *s, float t, float o)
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

void build_sleepy(const face_anim_t *a, face_scene_t *s, float t, float o)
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

void build_talking(const face_anim_t *a, face_scene_t *s, float t, float o)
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

void build_drinking(const face_anim_t *a, face_scene_t *s, float t, float o, bool outro)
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

void build_thinking(const face_anim_t *a, face_scene_t *s, float t, float o, bool outro)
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

// Wake word heard / listening: tall alert eyes, attentive little smile and ")))" sound-wave
// "ears" on both sides whose size and opacity follow the microphone level.
void build_listening(const face_anim_t *a, face_scene_t *s, float t, float o)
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
void build_confused(const face_anim_t *a, face_scene_t *s, float t, float o)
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
