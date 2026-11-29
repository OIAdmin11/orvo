// sui_settings_priv.h -- internals shared by the modules below
//   sui_settings.c     Settings entry points: enter / tick / gesture dispatch, view + live layer, cache key.
//   sui_set_wifi.c     Settings > Wi-Fi logic: scan list, join / forget flow, password entry, pairing.
//   sui_set_wifi_draw.c Settings > Wi-Fi drawing: status card, network list, join / forget / pair cards, live layer.
//   sui_set_kb.c       the on-screen keyboard: layout, hit testing, typing, drawing.
//   sui_set_tables.c   static tables: time zones, languages, open-source notices.
//   sui_set_rows.c     the Settings rows model: which rows each tab / sub page shows, and their geometry.
//   sui_set_draw.c     drawing the Settings pages: tabs, header, rows card, toggles, buttons, reset pages.
//   sui_set_input.c    touch handling for the Settings rows: taps, sliders, scrolling, sub pages, schedule rules.
//   sui_set_wizard.c   the first-run setup wizard: welcome, language, Wi-Fi, time zone, Home Assistant, privacy.
#pragma once
#include "screen_ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "sui_style.h"

/* ---------------------------------------------------------------- geometry */
// header
#define CLOSE_CX 748
#define CLOSE_CY 54
// status sset_card (left)
#define ST_X 24
#define ST_Y 104
#define ST_W 300
#define ST_H 352
#define BTN_Y (ST_Y + ST_H - 62)
#define BTN_H 46
// network list sset_card (right)
#define LS_X 340
#define LS_Y 104
#define LS_W 436
#define LS_H 352
#define REFRESH_CX (LS_X + LS_W - 38)
#define REFRESH_CY (LS_Y + 36)
#define ROW_Y0 (LS_Y + 70)
#define ROW_H 56
#define ROWS_VIS 5
// keyboard page
#define FLD_X 24
#define FLD_Y 84
#define FLD_W 600
#define FLD_H 62
#define JOIN_X 636
#define JOIN_W 140
#define CANCEL_X 644
#define CANCEL_Y 20
#define CANCEL_W 132
#define CANCEL_H 46
// modal cards (joining / forget)
#define MC_W 540
#define MC_H 300
#define MC_X ((SUI_W - MC_W) / 2)
#define MC_Y ((SUI_H - MC_H) / 2 + 10)
#define MB_Y (MC_Y + MC_H - 74)
#define MB_H 50

// buttons / press ids
enum { B_NONE = -1, B_CLOSE = 100, B_REFRESH, B_FORGET, B_PAIR, B_CANCEL, B_JOIN, B_EYE, B_MB_LEFT, B_MB_RIGHT,
       B_ROW = 200, B_KEY = 400 };
// special key codes
enum { K_SHIFT = 1, K_BKSP = 8, K_LAYER = 2 };

typedef struct { float x, y, w, h; int code; const char *label; } key_t_;

/* ---------------------------------------------------------------- geometry */
#define TAB_X0 268
#define TAB_PITCH 54
#define TAB_Y 28
#define TAB_H 52
#define CD_X 24
#define CD_Y 104
#define CD_W 752
#define CD_H 352
#define ROWH 64
#define SUBHDR 64                   // sub page header row (back button + title) inside the card

enum { B_TAB = 600, B_WBACK = 620, B_WNEXT, B_SUBBACK, B_SUBDEL, B_RESET_BTN, B_START, B_RROW = 700 };

/* ---------------------------------------------------------------- rows */
typedef enum { R_TOGGLE, R_SLIDER, R_SEG, R_NAV, R_INFO, R_STEP, R_DAYS, R_PICK } rk_t;
typedef struct {
    rk_t k;
    int id;
    const char *label;
    char sub[96];
    char val[80];
    bool on, dim, danger;
    int v, lo, hi, step;
    const char *opts[5];
    int n_opts, sel;
    bool edit;                      // toggle row whose left part opens an editor (schedule rules)
} row_t;

enum {
    RID_VOLUME = 1, RID_SOUNDS, RID_TEST, RID_BRIGHT, RID_IDLE, RID_IDLE_AFTER, RID_PCLOCK, RID_SCHED_ON, RID_SCHED_EDIT,
    RID_MIC, RID_WAKE, RID_PRIV, RID_PRIV_INFO, RID_TZ, RID_H24, RID_TIME, RID_HA_STATUS, RID_HA_HOST, RID_HA_PORT,
    RID_HA_NAME, RID_HA_HOW, RID_AB_NAME, RID_AB_FW, RID_AB_IP, RID_AB_MAC, RID_AB_SRC, RID_AB_LIC, RID_RULE_ADD,
    RID_R_MODE, RID_R_FROM, RID_R_UNTIL, RID_R_DAYS, RID_RAMBLE, RID_RAMBLE_QUIET, RID_RAMBLE_NOW, RID_QUIET, RID_LISTEN, RID_RULE0 = 100, RID_TZ0 = 200, RID_LANG0 = 300,
};

// Row scratch for drawing + hit-testing. 48 rows x ~240 B = 11.5 KB: far too big for the 8 KB render
// task stack (fw 1.5.1 overflowed it on every Settings section except Wi-Fi). Only the render task
// (or the single-threaded simulator) draws Settings or feeds it gestures, so one static buffer is safe.
#define ROWS_MAX 48
#define CTL_R (CD_X + CD_W - 28)                           // right edge of controls
#define SW_W 68
// slider pieces
#define SL_MINUS (CD_X + 316)
#define SL_PLUS (CD_X + CD_W - 128)
#define SL_T0 (SL_MINUS + 40)
#define SL_T1 (SL_PLUS - 40)
// stepper
#define STP_MINUS (CD_X + CD_W - 300)
#define STP_PLUS (CD_X + CD_W - 56)
// day chips
#define DAY_W 50
#define DAY_GAP 8
#define DAY_X0 (CTL_R - (7 * DAY_W + 6 * DAY_GAP))

#define WH_BADGE_X (ST_X + ST_W / 2)
#define WH_BADGE_Y (ST_Y + 96)

// shared between the modules (were file-static before the split)
float sset_ease_back(float t);
int sset_signal_level(int rssi);
const char *sset_signal_word(int rssi);

static inline int list_rows(const sui_wifi_t *w) { return w && w->available ? w->n + 1 : 0; }   // + "Other network..."

static inline bool in_rect(float x, float y, float rx, float ry, float rw, float rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }
static inline bool in_circle(float x, float y, float cx, float cy, float r) { float dx = x - cx, dy = y - cy; return dx * dx + dy * dy < r * r; }
bool sset_pw_ok(const sui_set_t *s);
int sset_kb_keys(int layer, key_t_ *k);
int sset_kb_hit(int layer, float x, float y);

/* ---------------------------------------------------------------- state */
static inline void touch(sui_set_t *s) { s->version++; }
void sset_go(sui_mgr_t *m, sui_set_page_t p);

static inline void press(sui_set_t *s, int id) { s->press = id; s->press_t = 0.f; touch(s); }
void sset_wifi_enter(sui_mgr_t *m);
void sset_wifi_tick(sui_mgr_t *m, float dt);
void sset_type_key(sui_mgr_t *m, int code, bool long_press);
bool sset_wifi_gesture(sui_mgr_t *m, const sui_gesture_t *g);
void sset_pill_button(sui_gfx_t *g, float x, float y, float w, float h, const char *label, sui_icon_t ic, bool dark,
                        bool pressed, int a, uint32_t col);
void sset_tail_fit(const sui_font_t *f, const char *in, char *out, size_t on, int max_w);
float sset_caret_x(const sui_set_t *s);
void sset_draw_kb(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_modal_card(sui_gfx_t *g, float e, float *y_out);
void sset_modal_buttons(sui_gfx_t *g, float y, const char *l, const char *r, uint32_t rcol, const sui_set_t *s, int a);
void sset_draw_pair(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w);
void sset_wifi_view(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float enter, float t);
int sset_live_rects(const sui_mgr_t *m, const sui_wifi_t *w, int r[][4]);
bool sset_wifi_live(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float t);
uint32_t sset_wifi_key(const sui_mgr_t *m, const sui_wifi_t *w);
extern const sui_tz_t k_tz[];
extern const sui_lang_t k_lang[];
extern const sui_notice_t k_notice[];
extern const uint16_t k_idle_opts[4];
extern row_t s_rows[ROWS_MAX];
void sset_fmt_hm(char *o, size_t n, int min, bool h24);
int sset_sub_rows_vis(const sui_set_t *s);
int sset_build_rows(const sui_mgr_t *m, const sui_wifi_t *w, row_t *r, int max);

/* ---------------------------------------------------------------- row geometry + drawing */
static inline float rows_y0(const sui_set_t *s) { return CD_Y + (s->sub ? SUBHDR : 10); }
static inline float row_h(const sui_set_t *s) { return s->sub == SUI_SUB_LICENSE ? 40.f : (s->sub == SUI_SUB_TZ ? 56.f : (float)ROWH); }
void sset_seg_geom(const row_t *r, float *xs, float *ws);
void sset_draw_row(sui_gfx_t *g, const sui_set_t *s, const row_t *r, int idx, float x0, float y, float w, float h, int a);
void sset_card(sui_gfx_t *g, float x, float y, float w, float h, float e);
void sset_scroll_bar(sui_gfx_t *g, float x, float y, float h, int first, int vis, int total, int a);
float sset_para(sui_gfx_t *g, const sui_font_t *f, float x, float y, int w, float lh, const char *txt, uint32_t col, int a);
void sset_privacy_body(sui_gfx_t *g, float x, float y, int w, int a);
void sset_settings_header(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_draw_rows_card(sui_gfx_t *g, const sui_mgr_t *m, const sui_wifi_t *w, float e);
void sset_draw_reset(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_draw_reset_confirm(sui_gfx_t *g, const sui_mgr_t *m);
void sset_wiz_header(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_mascot(sui_gfx_t *g, float cx, float cy, float s, float t, int a);
void sset_wiz_welcome(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_wiz_lang(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_wiz_time(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_wiz_ha(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_wiz_privacy(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_wiz_done(sui_gfx_t *g, const sui_mgr_t *m, float e);
void sset_sec_go(sui_mgr_t *m, int sec);
void sset_sub_go(sui_mgr_t *m, int sub);
void sset_wiz_go(sui_mgr_t *m, int step);
void sset_cfg_changed(sui_mgr_t *m);
void sset_scroll_by(sui_set_t *s, int n, int vis, int dir);
void sset_sub_back(sui_mgr_t *m);
bool sset_rows_gesture(sui_mgr_t *m, const sui_gesture_t *g);
bool sset_wiz_gesture(sui_mgr_t *m, const sui_gesture_t *g);
