#!/usr/bin/env bash
# Rebuild everything for Orvo TV v3 (about 6-8 minutes). Needs a Python env with build123d (see ../../README.md).
set -euo pipefail
cd "$(dirname "$0")"
PY=${PY:-python3}
$PY build_tv_v3.py        # parts -> step/ stl/ plates, FIT_REPORT.md, basic renders
$PY fit_check_v3.py       # real Waveshare STEP interference + alignment -> FIT_CHECK_v3.md / fit_check_v3.json
$PY render_v3.py          # exploded / inside / section renders with the real board
$PY make_assembly_v3.py   # assembly STEPs + one 3MF per part
