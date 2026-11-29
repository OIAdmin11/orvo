#!/usr/bin/env bash
# Build the screen-mode simulator from the firmware sources and render docs/screens/.
set -e
cd "$(dirname "$0")"
CORE=../../components/face_core
UI=../../components/screen_ui
MUS=../../components/orvo_music
CJSON=${CJSON_DIR:-${IDF_PATH:-$HOME/esp/esp-idf}/components/json/cJSON}
${CC:-cc} -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -ffast-math -I$CORE/include -I$UI/include -I$MUS/include -I"$CJSON" \
  screen_sim.c $CORE/face_render.c $CORE/face_anim.c $CORE/face_sched.c $CORE/can_sprite.c \
  $UI/sui_gfx.c $UI/sui_fonts.c $UI/sui_views.c $UI/sui_mode.c $UI/sui_cal.c $UI/sui_show.c $UI/sui_compose.c $UI/sui_music.c $MUS/orvo_music_dsp.c \
  "$CJSON/cJSON.c" -lm -o screen_sim
echo "built tools/screen_sim/screen_sim"
