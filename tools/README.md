# Tools

Firmware-specific tools (simulators, screen renderer, test server, font and sprite generators)
are in [`firmware/tools/`](../firmware/tools/). This folder has the stand-alone helpers:

| Path | What |
|---|---|
| `p4-audio-test/` | First ESP-IDF bring-up program: beeps, records 3 s from the ES8311 mic and plays it back (ESP32-P4-Module-DEV-KIT) |
| `csplit.py` | Splits one large C file into cohesive modules plus a private header (used to keep every source file at 400 lines or less) |
