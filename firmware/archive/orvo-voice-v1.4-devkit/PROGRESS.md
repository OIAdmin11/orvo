# Orvo voice: progress notes (checkpoint log)

## Done (19:17 CST, Nov 13 2026)
- Architecture: Wyoming satellite in ESP-IDF (components/orvo_sat, POSIX sockets + pthreads), HA runs wake/STT/intent/TTS.
- face_core: + EXPR_LISTENING, EXPR_CONFUSED (EXPR_IDLE_COUNT=6 for scheduler/q), face_voice.c director,
  face_intent_map.c (THE pairing table).
- main/: audio_p4.c (ES8311 on BSP I2C), net.c (Wi-Fi esp_wifi_remote 0.14.5 / esp_hosted 1.4.7, or Ethernet IP101; NVS creds via :wifi; mDNS _wyoming._tcp),
  input.c (':' commands, BOOT disabled with Ethernet), main.c.
- `idf.py build` esp32p4: OK (Wi-Fi default, build/orvo.bin 1.15 MB). Ethernet variant built OK in /tmp/orvo_eth_build.
- tools/sim/orvo_sim + test_intent_map (12/12 pass); tools/ha_emulator fake_ha.py + run_scenarios.py:
  5 scenarios ALL PASS with scripted wake (previews/voice-*.gif/.mp4, voice-e2e-results.json); test_audio_path.py PASS (corr 0.99996).
- Wake word training (tools/wakeword/train_hey_orvo.py, venv wakeword-data/.venv):
  v1: recall 0.93 held-out synthetic, but 5.6-9.9 false accepts/h -> not good enough.
  v2 running (more ACAV slices + hard-negative mining, 40k steps) -> wakeword-data/out/train3.log

## TODO
- Evaluate v2 metrics; decide shipped status (trained-but-experimental vs placeholder).
- Real-wake e2e run (--wake-model, held-out speaker).
- README fill-in (/tmp/readme_body.md template + /tmp/readme_parts.py), prebuilt/, zip.
- 19:19 v2 model done: recall 0.906@0.5 (synthetic held-out), 0.93 FA/h on unseen 5.3 h; copied to wakeword/. Next: real-wake e2e.

## Checkpoint 2026-11-13 19:23 CST – real-wake e2e + README
- Real-wake e2e (hey_orvo.tflite in fake_ha, held-out speaker 850): 5/5 PASS, score 1.0, detection 72–95 ms after phrase end. Copied to previews/realwake/.
- README.md assembled from tools/_readme_src (windows/hookup/sources from face-anim README, wake.md, verified table).
- Next: zip + clean-build check from extracted zip.
- Zip built (8.3 MB, 78 files); clean build from extracted zip: EXIT 0, orvo.bin OK. DONE.
- 2026-11-14 08:25 CST fw 1.1.0-onboarding: SoftAP Orvo-Setup captive portal, web dashboard + /face /status API, :face/:setup, WPA_PSK threshold, every disconnect reason logged. build-rev1 OK, prebuilt-rev1 updated.
- 2026-11-14 08:43 CST fw 1.2.0-portal2: redesigned portal.html (glass slide deck, animated SVG Orvo, WebAudio sfx, dashboard), served gzipped (14.4 KB). previews/portal2/.

## 2026-11-14 22:45 CST: fw 1.3.0 screen modes
- components/screen_ui (portable): modes face/photos/calendar, schedule, gestures, calendar parser, glass views, slideshow, compositor; screen_sim tests 28/28.
- main/screen_app.c, photos.c (SD shared-host mount + flash FAT "photos" fallback, HW JPEG), touch (GT911 polled), chimes (speaker lock in audio_p4), portal endpoints /screen /screen/config /calendar /photos*, portal.html cards.
- face_intent_map: screen-* rules. Partition table: photos FAT 0x610000 (9.9 MB).
- build-rev1 OK: orvo.bin 0x19f2f0 (73% free). prebuilt-rev1/orvo-v1.3.0.bin + partition-table-v1.3.0.bin + bootloader-v1.3.0.bin.
- homeassistant/: orvo_screen package, sentences, blueprint, examples, INSTALL.md; orvo_music package + sentences + music/MUSIC_SETUP.md (Music Assistant: Spotify + Audible).
- docs/USER_GUIDE.md, docs/screens/*.png + story mp4. NOT flashed, not tested on hardware (screen not arrived).

## 2026-11-14 23:15 CST: fw 1.4.0 music player + Now Playing
- components/orvo_music (sendspin-cpp 0.9.5: player/controller/metadata/artwork; FLAC/PCM 48k mono → 16k FIR), speaker sharing in audio_p4, pause/resume around conversations.
- screen_ui: SUI_MODE_MUSIC + sui_music.c (glass Now Playing), mode/session logic, menu tile, voice phrases; sim tests 55/55.
- main: music_app.c, screen_app integration (art decode via photos_decode_jpeg), portal /music, /music/config, /music/art + dashboard card, :music console.
- build-rev1 OK: orvo.bin 0x23efa0 (63% free). prebuilt-rev1/orvo-v1.4.0.bin (bootloader/partition table unchanged from v1.3.0).
- HA: orvo_music package → input_text.orvo_music_player (default media_player.orvo), orvo_music_control + phrases; screen select/blueprint gain Music. Docs updated. NOT flashed, not tested on hardware.
