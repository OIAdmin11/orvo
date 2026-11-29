// face_core -- portable (ESP-IDF + desktop) face renderer, animator and scheduler.
// Landscape canvas 800x480 RGB565. No dynamic allocation inside the hot path.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FACE_W 800
#define FACE_H 480
// The can sprite is pre-rotated at 0, -2, ... -28 degrees (cw-positive) for speed.
#define FACE_CAN_ANGLE_STEP 2
#define FACE_CAN_ANGLES 15

/* ------------------------------------------------------------------ expressions */
typedef enum {
    EXPR_HAPPY = 0,
    EXPR_FIERCE,
    EXPR_SLEEPY,
    EXPR_TALKING,
    EXPR_DRINKING,
    EXPR_THINKING,
    // voice-assistant-only faces (never picked by the idle scheduler / q cycling)
    EXPR_LISTENING,     // wake word heard: tall alert eyes + "sound wave" ears that follow the mic level
    EXPR_CONFUSED,      // error / not understood: lopsided eyes, head shake, squiggle mouth, "?"
    EXPR_COUNT
} face_expr_t;

// The first EXPR_IDLE_COUNT expressions are the idle/random set (scheduler, 'q', BOOT, keys 1..6).
#define EXPR_IDLE_COUNT 6

const char *face_expr_name(face_expr_t e);

/* ------------------------------------------------------------------ scene / primitives */
typedef enum {
    PRIM_ELLIPSE = 1,   // filled ellipse, optional rotation, optional half-plane cut
    PRIM_STROKE,        // round-capped thick polyline
    PRIM_POLYGON,       // filled polygon (even-odd)
    PRIM_SPRITE,        // the READY BULL can sprite (rotated / translated)
} prim_kind_t;

#define PRIM_MAX_PTS 48
#define SCENE_MAX_PRIMS 40

typedef struct {
    uint8_t kind;
    uint8_t alpha;          // 0..255 opacity
    uint16_t color;         // RGB565
    uint16_t npts;
    uint16_t has_cut;
    float cx, cy, rx, ry, angle_deg;   // ellipse / sprite (cx,cy = sprite anchor, angle = cw degrees)
    float cut_nx, cut_ny, cut_c;       // keep pixels where nx*x + ny*y <= c
    float width;                       // stroke width
    float pts[PRIM_MAX_PTS][2];
} face_prim_t;

typedef struct {
    int count;
    uint16_t bg;
    face_prim_t prims[SCENE_MAX_PRIMS];
} face_scene_t;

/* ------------------------------------------------------------------ renderer */
typedef struct {
    int x0, y0, x1, y1;   // half-open
} face_rect_t;

typedef struct {
    uint16_t *fb;                 // FACE_W * FACE_H RGB565, landscape
    face_scene_t prev;
    bool have_prev;
    uint8_t *scratch;             // coverage scratch FACE_W*FACE_H bytes
    float *rowcov;                // polygon row accumulator (FACE_W+2 floats)
    // cached pre-rotated can sprites (fast path), one per FACE_CAN_ANGLE_STEP degrees
    struct {
        uint16_t *rgb;
        uint8_t *a;
        int w, h;
        float ox, oy;      // anchor position inside the cached sprite
    } can[FACE_CAN_ANGLES];
    // stats from last frame
    int last_dirty_px;
    int last_rect_count;
} face_renderer_t;

// Memory is supplied by caller (so the device can put it in PSRAM).
// fb: FACE_W*FACE_H*2 bytes, scratch: FACE_W*FACE_H bytes, rowcov: (FACE_W+2)*4 bytes,
// can_pool: face_can_cache_bytes() bytes (or NULL: rotate the can on the fly, slower).
size_t face_can_cache_bytes(void);
void face_renderer_init(face_renderer_t *r, uint16_t *fb, uint8_t *scratch, float *rowcov,
                        void *can_pool, size_t can_pool_bytes);

// Render a scene into r->fb, redrawing only regions whose primitives changed.
// Writes the bounding box of all updated pixels into *dirty (may be empty) and
// returns true if anything changed.
bool face_render(face_renderer_t *r, const face_scene_t *s, face_rect_t *dirty);
// Force the next face_render() to redraw the whole frame.
void face_render_invalidate(face_renderer_t *r);

/* ------------------------------------------------------------------ animator */
typedef enum { PHASE_OUT = 0, PHASE_IN, PHASE_HOLD } face_phase_t;

typedef struct {
    uint32_t rng;
    face_expr_t cur, next;
    face_phase_t phase;
    float phase_t;        // time in current phase
    float t;              // time since current expression started its intro
    float now;            // global clock
    float out_from;       // open-amount when the outro started
    // shared blink
    float blink_next, blink_t0;
    int blink_double;
    // happy
    float happy_pulse_next, happy_pulse_t0;
    // fierce
    float fierce_shake_next, fierce_shake_t0;
    // sleepy
    float sleepy_nod_next, sleepy_nod_t0;
    // talking
    float talk_m, talk_v, talk_target, talk_next, talk_pause_until, talk_word_end;
    float talk_level_ext;            // <0: auto babble, else 0..1 from audio
    // thinking
    float think_gx, think_gy, think_tx, think_ty, think_glance_next;
    float think_twitch_next, think_twitch_t0;
    // listening
    float listen_level_ext;          // 0..1 mic level (set by the voice layer)
    float listen_m;                  // smoothed level
    float listen_pop_t0;             // last "alert pop" (wake) time
    // confused
    float confused_shake_next, confused_shake_t0;
    // speaker / quiet-mode button drawn with the face (face_hud_t)
    uint8_t hud;
    float hud_x, hud_y, hud_r;
} face_anim_t;

// Small round button drawn over the face (the caller decides where it is and hit-tests taps on it).
typedef enum { FACE_HUD_NONE = 0, FACE_HUD_SPEAKER, FACE_HUD_QUIET } face_hud_t;

void face_anim_init(face_anim_t *a, face_expr_t first, uint32_t seed);
// Begin a transition to `e` (outro of current, then intro of e).
void face_anim_go(face_anim_t *a, face_expr_t e);
void face_anim_update(face_anim_t *a, float dt);
void face_anim_build(const face_anim_t *a, face_scene_t *s);
// Audio hook for the talking face: level 0..1 drives the mouth; pass <0 for auto babble.
void face_anim_set_talk_level(face_anim_t *a, float level);
// Mic hook for the listening face: level 0..1 (RMS-ish) makes the eyes/sound-wave ears react.
void face_anim_set_listen_level(face_anim_t *a, float level);
// Speaker button over the face: FACE_HUD_SPEAKER (tap to go quiet), FACE_HUD_QUIET (slashed, red) or NONE.
void face_anim_set_hud(face_anim_t *a, face_hud_t hud, float x, float y, float r);
// Expression that is (or is about to be) on screen.
face_expr_t face_anim_target(const face_anim_t *a);

/* ------------------------------------------------------------------ scheduler */
typedef struct {
    uint32_t rng;
    uint32_t dwell_min_ms, dwell_max_ms;
    float next_switch;     // seconds (scheduler clock)
    float now;
    bool paused;
    face_expr_t cur;
} face_sched_t;

void face_sched_init(face_sched_t *s, face_expr_t cur, uint32_t dwell_min_ms, uint32_t dwell_max_ms, uint32_t seed);
// Advance clock; returns true and sets *out when it is time for a new random expression
// (never the same as the current one).
bool face_sched_tick(face_sched_t *s, float dt, face_expr_t *out);
// Manual advance to the next expression in order; resets the random timer.
face_expr_t face_sched_next(face_sched_t *s);
// Jump to a specific expression; resets the random timer.
void face_sched_jump(face_sched_t *s, face_expr_t e);

#ifdef __cplusplus
}
#endif
