// app.h -- small glue API between main.c (face task) and the network side (portal.c).
#pragma once
#include <stdbool.h>
#include "face_core.h"

// Parse a face name ("happy", "fierce", "drink", "ready bull", ...). "idle"/"auto"/"normal"
// returns true with *out = EXPR_COUNT (meaning: back to normal idle behaviour).
bool app_face_parse(const char *name, face_expr_t *out);
// Thread-safe: queue a face change for the render task (core 1). hold_s: seconds to keep it
// (<0 = default 8 s, 0 = until the next command / 'q'). e == EXPR_COUNT returns to idle.
bool app_face_request(face_expr_t e, float hold_s, const char *source);
// Expression currently on screen (or being transitioned to); safe from any task.
face_expr_t app_face_current(void);
// Comma-separated list of accepted face names (for help / errors).
const char *app_face_names(void);
// True while the setup portal wants the on-screen onboarding cue.
void app_set_setup_cue(bool on, const char *qr_text);
