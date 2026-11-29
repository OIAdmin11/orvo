# Faces

| Folder | What |
|---|---|
| `design/` | Face design generators (Python + Pillow) and their output: style explorations (`styles/`, `v2/`), the v3 ink style (`v3/`) and the final set (`final/`) as PNG sheets, per-expression PNGs and SVGs |
| `face-anim/` | Standalone ESP-IDF demo that animates the six faces (happy, fierce, sleepy, talking, drinking, thinking) on the ESP32-P4-Module-DEV-KIT + 4-DSI-TOUCH-A. `previews/` holds GIFs rendered by the same C code on a PC |

The face renderer used by the current firmware lives in `firmware/components/face_core/`, and
its sprite generators in `firmware/tools/faces_src/`.

Rebuild the demo: `cd face-anim && idf.py set-target esp32p4 build` (ESP-IDF v5.5.4).
PC previews: `face-anim/tools/make_previews.sh`.
