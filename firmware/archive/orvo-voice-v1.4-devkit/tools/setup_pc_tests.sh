#!/usr/bin/env bash
# One-time setup for the PC tests (Ubuntu / WSL / macOS): Python venv + Piper voices +
# openWakeWord feature models.  Everything goes into tools/.pc (git-ignored, not in the zip).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
PC="$HERE/.pc"; mkdir -p "$PC/data"
python3 -m venv "$PC/venv"
"$PC/venv/bin/pip" install -q --upgrade pip
"$PC/venv/bin/pip" install -q "wyoming==1.11.0" piper-tts numpy scipy pillow onnxruntime
# tensorflow is only needed for the REAL wake word test / training (big download):
if [ "${WITH_TF:-0}" = 1 ]; then "$PC/venv/bin/pip" install -q tensorflow-cpu; fi
cd "$PC/data"
HF=https://huggingface.co/rhasspy/piper-voices/resolve/main/en/en_US
get() { [ -s "$1" ] || curl -fL --retry 3 -o "$1" "$2"; }
get libritts.onnx      $HF/libritts_r/medium/en_US-libritts_r-medium.onnx
get libritts.onnx.json $HF/libritts_r/medium/en_US-libritts_r-medium.onnx.json
get lessac.onnx        $HF/lessac/medium/en_US-lessac-medium.onnx
get lessac.onnx.json   $HF/lessac/medium/en_US-lessac-medium.onnx.json
OWW=https://github.com/dscripka/openWakeWord/releases/download/v0.5.1
get melspectrogram.onnx  $OWW/melspectrogram.onnx
get embedding_model.onnx $OWW/embedding_model.onnx
if [ "${WITH_TRAINING_DATA:-0}" = 1 ]; then
  FEAT=https://huggingface.co/datasets/davidscripka/openwakeword_features/resolve/main
  get validation_set_features.npy $FEAT/validation_set_features.npy
  # first 1.6 GB (~520k windows) of the 17 GB ACAV100M negative feature set
  [ -s acav_part.npy ] || curl -fL -r 0-1599999999 -o acav_part.npy $FEAT/openwakeword_features_ACAV100M_2000_hrs_16bit.npy
fi
echo "ready: $PC/venv/bin/python, data in $PC/data"
