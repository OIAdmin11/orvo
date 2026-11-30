#!/usr/bin/env bash
# Build the screen-mode simulator from the firmware sources and render docs/screens/.
set -e
cd "$(dirname "$0")"
CORE=../../components/face_core
UI=../../components/screen_ui
MUS=../../components/orvo_music
CJSON=${CJSON_DIR:-${IDF_PATH:-$HOME/esp/esp-idf}/components/json/cJSON}
${CC:-cc} -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Werror=frame-larger-than=3072 -ffast-math -I$CORE/include -I$UI/include -I$MUS/include -I"$CJSON" \
  screen_sim.c sim_stills.c sim_test.c sim_test_settings.c sim_test_ramble.c sim_test_stories.c sim_test_weather.c $CORE/face_render.c $CORE/face_raster.c $CORE/face_anim.c $CORE/face_shapes.c $CORE/face_expr.c $CORE/face_hud.c $CORE/face_sched.c $CORE/can_sprite.c \
  $UI/*.c $MUS/orvo_music_dsp.c \
  "$CJSON/cJSON.c" -lm -o screen_sim
echo "built tools/screen_sim/screen_sim"
