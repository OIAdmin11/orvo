#!/usr/bin/env bash
# Build the desktop preview tool (Linux/macOS, gcc or clang).
set -e
cd "$(dirname "$0")"
CORE=../../components/face_core
${CC:-cc} -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wno-unused-parameter -I$CORE/include \
  preview.c $CORE/face_render.c $CORE/face_raster.c $CORE/face_anim.c $CORE/face_shapes.c $CORE/face_expr.c $CORE/face_hud.c $CORE/face_sched.c $CORE/can_sprite.c -lm -o face_preview
echo "built tools/preview/face_preview"
