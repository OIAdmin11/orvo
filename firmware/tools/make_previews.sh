#!/usr/bin/env bash
# Render desktop previews with the SAME C code that runs on the ESP32-P4.
# Needs: gcc/clang, ffmpeg.   Output: previews/*.gif, previews/demo-all-six.mp4/.gif
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/previews"
mkdir -p "$OUT"
"$ROOT/tools/preview/build.sh"
P="$ROOT/tools/preview/face_preview"
FPS=25
gif() { # $1=out.gif $2=width ; stdin raw rgb24 800x480
  ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s 800x480 -r $FPS -i - \
    -vf "scale=$2:-2:flags=lanczos,split[a][b];[a]palettegen=max_colors=64:stats_mode=full[p];[b][p]paletteuse=dither=none" \
    -loop 0 "$1"
}
declare -A SECS=([happy]=7 [fierce]=7 [sleepy]=8 [talking]=6 [drinking]=9 [thinking]=7 [listening]=6 [confused]=6)
for e in happy fierce sleepy talking drinking thinking listening confused; do
  "$P" clip "$e" "${SECS[$e]}" $FPS 2>/dev/null | gif "$OUT/$e.gif" 800
  echo "$(du -h "$OUT/$e.gif" | cut -f1)  $OUT/$e.gif"
done
# all six, in order, as if 'q' were pressed every 5.5 s
"$P" demo 5.5 30 2>/dev/null | ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s 800x480 -r 30 -i - \
  -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart "$OUT/demo-all-six.mp4"
"$P" demo 5.5 $FPS 2>/dev/null | gif "$OUT/demo-all-six.gif" 480
du -h "$OUT"/demo-all-six.*
