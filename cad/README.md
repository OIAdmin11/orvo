# CAD

All housings are parametric Python (build123d on OpenCascade). Each design folder
has its build script, the generated STEP / STL / 3MF files and renders. STL, 3MF and STEP
files are stored with Git LFS (`git lfs install` before cloning, or download them from the
release).

| Folder | Status | For |
|---|---|---|
| [`housings-v3/tv/`](housings-v3/tv/) | **current** | Retro TV v3 for the Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 |
| `housings-v3/lib/` | current | shared geometry helpers (`orvo_common.py`) |
| [`archive/housings-v2/`](archive/housings-v2/) | superseded | v2 concepts (Owl, Pebble, Astronaut, Retro TV v2.0/v2.1) for the older ESP32-P4-Module-DEV-KIT + 4-DSI-TOUCH-A display |

## Rebuild the current housing

```bash
python3 -m venv .venv && . .venv/bin/activate
pip install build123d numpy scipy trimesh pillow
cd cad/housings-v3/tv
# optional, for the fit check and the "with board" renders: download the board STEP
# (board-20260411.stp) from the Waveshare wiki and save it here as board.stp
./run_all.sh
```

The Waveshare board model is not redistributed here (it is Waveshare's file), so
`tv3_assembly_with_board.step` is not included; `run_all.sh` regenerates it when `board.stp`
is present.
