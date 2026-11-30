#!/usr/bin/env bash
# Build the Linux simulator from the same sources as the firmware.
set -e
cd "$(dirname "$0")"
CORE=../../components/face_core
SAT=../../components/orvo_sat
CJSON=${CJSON_DIR:-${IDF_PATH:-$HOME/esp/esp-idf}/components/json/cJSON}
if [ ! -f "$CJSON/cJSON.c" ]; then echo "cJSON not found (set CJSON_DIR or IDF_PATH)"; exit 1; fi
${CC:-cc} -O2 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Werror=frame-larger-than=3072 -pthread \
  -I$CORE/include -I$SAT/include -I"$CJSON" \
  orvo_sim.c $CORE/face_render.c $CORE/face_raster.c $CORE/face_anim.c $CORE/face_shapes.c $CORE/face_expr.c $CORE/face_hud.c $CORE/face_sched.c $CORE/can_sprite.c \
  $CORE/face_voice.c $CORE/face_intent_map.c $SAT/orvo_sat.c $SAT/sat_send.c $SAT/sat_audio.c $SAT/sat_vad.c $SAT/sat_events.c $SAT/sat_timer.c $SAT/sat_server.c $SAT/wy_proto.c "$CJSON/cJSON.c" \
  -lm -o orvo_sim
echo "built tools/sim/orvo_sim"
${CC:-cc} -O1 -std=gnu11 -Wall -Wextra -pthread -I$CORE/include test_intent_map.c $CORE/face_voice.c \
  $CORE/face_intent_map.c $CORE/face_anim.c $CORE/face_shapes.c $CORE/face_expr.c $CORE/face_hud.c $CORE/face_sched.c $CORE/can_sprite.c -lm -o test_intent_map
echo "built tools/sim/test_intent_map"
