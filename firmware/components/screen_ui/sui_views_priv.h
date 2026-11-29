// sui_views_priv.h -- internals shared by the modules below
//   sui_views.c        what Orvo's screen modes look like (light glass on Orvo's seafoam world): backdrop, photo clock/controls, toast, menu, badges.
//   sui_view_cal.c     the calendar view: agenda cards for today and the coming days.
#pragma once
#include "screen_ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "sui_style.h"

// shared between the modules (were file-static before the split)
extern const char *k_wday3[7];
extern const char *k_mon3[12];
void fmt_clock(char *out, size_t n, const struct tm *tm, bool h24, char *ampm, size_t an);
void mini_orvo(sui_gfx_t *g, float x, float y, float w, float h, float a01);
