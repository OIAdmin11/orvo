// sui_mode_priv.h -- internals shared by the modules below
//   sui_mode.c         screen-mode names, config defaults, schedules, touch gesture recognition and voice commands.
//   sui_mgr.c          the screen-mode manager: requests, transitions, carousel and gesture handling.
#pragma once
#include "screen_ui.h"
#include <stdio.h>
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <strings.h>

// shared between the modules (were file-static before the split)
