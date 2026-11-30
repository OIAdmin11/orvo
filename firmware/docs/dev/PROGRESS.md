## v1.5.12 (Nov 30 2026)
- Weather card: a weather question in the transcript ("what's the weather", "will it rain tomorrow",
  "forecast", "do I need an umbrella", "how cold is it outside") brings up an animated full-screen scene:
  procedural sun, moon + stars, clouds, rain, pouring rain, snow, sleet, hail, lightning, fog, wind
  (components/screen_ui/sui_wx_art.c), a card with temperature, condition, high / low, humidity / wind and
  a tip from mini Orvo, and a strip with the next 6 hours, or the next days ("tomorrow" shows tomorrow
  in the card and highlights it). Stays while the reply plays + 12 s (max 2 min), a touch closes it,
  never over Settings or setup. Fades in / out over 0.35 s.
- Cheap: static layer drawn once per push / view; only the 380x300 art area is redrawn, at 15 fps; the
  mode underneath isn't drawn while the card is opaque. Two extra 750 KB frames in PSRAM.
- Data: homeassistant/packages/orvo_weather.yaml pushes the weather entity + weather.get_forecasts
  (hourly + daily) to POST /weather every 10 min, on change and at start-up (no token on Orvo).
  GET /weather shows what Orvo has. Optional script "Weather forecast" for AI agents.
- screen_sim weather <dir> [frames]: one still per condition; screen_sim test covers parser, matcher, timing.

## v1.5.11 (Nov 30 2026)
- Timers on screen: the soonest timer counts down in a pill at the top left (name, paused, "+N" more
  timers; on the calendar over its "Updated" line, on Now Playing under the card; hidden in Settings).
  components/screen_ui/sui_timer.c, main/scr_timer.c, sim stills 8 / 8b / 8c.
- When one finishes: a soft two-note chime (E6 -> C6, rendered once into PSRAM) every 2 s at the set
  volume, and a "Time's up!" card with a big Dismiss button over any screen; up to 5 minutes. Quiet mode
  keeps it silent. Not mixed into a spoken reply.
- Dismiss: the button, the wake word (the mic is no longer muted while ringing), or a dismissal phrase
  ("dismiss the timer", "stop", "turn off the alarm", "okay thanks"...) while ringing or within 20 s
  after. HA has forgotten the finished timer, so with no other timer left its "couldn't find that
  timer" reply is dropped (a short confirm tone plays instead). components/orvo_sat/sat_timer.c.
- timer-updated keeps the name and honours is_active (pause / resume / add time). Optional HA package
  homeassistant/packages/orvo_timer.yaml answers the dismiss phrases with "Okay.".
- Settings > About source link: https://github.com/OIAdmin11/orvo.

## v1.5.10 (Nov 22 2026)
- Time to speak defaults to **Off**, which bypasses the listen gate (v1.5.8 timing). Short / Normal /
  Patient remain available. A saved v1.5.9 value is moved to Off once so this board picks it up.
- The 300 ms mic mute after the wake chime and the pre-roll stay with the gate: with Off they would
  add a perceptible delay, so they do not run.
- HA Finished speaking detection is restored to Default (0.7 s). The orvo_listen.yaml one-shot no
  longer sets Relaxed.

## v1.5.9 (Nov 22 2026)
- Merged voice-clarity: I2S at 24 kHz, 3:2 mic decimator so the HA stream stays 16 kHz, speaker EQ + limiter.
- Listen wait after the wake word: firmware sends silence until real speech (or the chosen timeout),
  so a pause after "Hey Orvo" no longer ends the listen. Settings > Voice > Time to speak
  (Short 4 s / Normal 8 s / Patient 15 s), `:listen short|normal|patient`, saved in NVS.
- Wake chime is muted on the mic so it cannot trip end-of-speech detection.
- HA's Finished speaking detection should be Relaxed (1.25 s trailing silence) for mid-sentence pauses.

# Orvo voice: progress notes (checkpoint log)

## v1.5.8 (Nov 18 2026)
- Stories no longer use AI or tokens: 40 built-in goofy, kid-friendly stories (~85-100 words, 30-45 s) in flash
  (components/screen_ui/sui_stories_a.c / _b.c), picked from a no-repeat shuffle bag (sui_story_bag_next, saved
  in NVS orvo_scr/story_bag; never the same story twice in a row across rounds). Orvo POSTs {"story": "..."} to
  the orvo_ramble webhook; HA only announces it (Piper TTS, local). script.orvo_write_story / ai_task and the topic
  and fallback lists are gone. "Tell me a story" now answers "story time!" and asks Orvo (rest_command.orvo_screen
  action=story); a story asked for while Orvo is talking waits up to 60 s for him to finish. Status "stories" adds
  library / last_story. screen_sim checks the library (JSON-safe, length, banned words, no duplicates) and the bag.

## v1.5.7 (Nov 18 2026)
- Story face removed: stories now look exactly like a normal reply (thinking while HA writes it, the normal talking
  face while it plays, happy after; no story / HA unreachable -> straight back to idle). EXPR_SILLY, its renderer,
  the "silly face" phrases and the story face rule are gone; the idle rotation is back to the original 6 faces.
  The goofy, kid-friendly story prompt and all story scheduling / controls / quiet mode are unchanged.

## v1.5.6 (Nov 18 2026)
- The story persona is now silly and goofy instead of tipsy: EXPR_SILLY face (googly eyes, one big and one small,
  pupils that cross and roll, raised eyebrow, tongue-out grin, a boing bounce every 3.5-7 s); HA prompt and canned
  lines rewritten (kid friendly: puns, wacky tangents, giggles). Between boings only pupils + tongue move (15 Hz).
  Console / API face names: silly, goofy, buddy, ramble.

## v1.5.5 (Nov 18 2026)
- "Old buddy" stories: a new story face (replaced by the silly face in v1.5.6), also in the
  random idle rotation. Orvo picks when (sui_ramble: Off / Rarely 2-4 h / Sometimes 45-90 min / Often 15-30 min,
  quiet hours 22:00-08:00 by default, only when idle: face >= 60 s idle or photos, no music / conversation /
  menu) and POSTs a local-only HA webhook (no token on Orvo); HA's package (homeassistant/packages/orvo_ramble.yaml)
  writes the story with ai_task.generate_data and plays it with assist_satellite.announce; fallback lines if
  writing fails. Settings > Voice > Stories / Quiet at night / Tell me one now; `:ramble`; /screen?action=ramble;
  config keys ramble, ramble_quiet, quiet_start, quiet_end; status "stories". Story-face sway steps at 15 Hz so the
  full-face redraw only happens every other frame (render 22.5 -> ~14 ms avg on device).
- Quiet mode (mute): speaker button drawn with the face (scene primitives, so no full-frame copy), Settings >
  Sound > Quiet mode, "be quiet" / "unmute" (on device + homeassistant/packages/orvo_quiet.yaml), `:quiet`,
  config key quiet. The speaker writes silence at the normal pace (PA off), so replies still "play" and the face
  still talks; no chimes, timer beeps, music or stories. Wake word keeps listening. `:audio` shows QUIET MODE.
- HA: Orvo's DHCP address changed (.163 -> .248) and broke HA -> Orvo REST calls; give Orvo a DHCP reservation.

## v1.5.4 (Nov 18 2026)
- Mic stalls / HA reconnects: the Orvo<->router hop (2.4 GHz ch 6) stalled 1-5 s every ~30 s while server<->router
  stayed clean, and the stalls followed the C6's 802.11ax mode. Now b/g/n only (`:link proto ax` to retry ax).
  10-min soak, server->Orvo ping: median 48 -> 32 ms, p90 379 -> 133, p99 2416 -> 470, max 4911 -> 1109 ms,
  pings >1 s 105 -> 1; mic chunks >1 s 14 -> 1; HA reconnects 1 -> 0. `:link` console: ps/proto/bw/gateway probe.
- Audio: speaker volume curve reaches full ES8311 output at 100 % (70 % was -15 dB, now -5.4 dB). Mic: ES7210
  PGA 24 -> 33 dB, + 6 dB digital make-up gain with a soft limiter above -3 dBFS (MIC1+MIC2 averaged).
  `:audio` prints the gain chain and mic / speaker levels (peak, loudest 100 ms, average).

## v1.5.3 (Nov 18 2026)
- Crash fix (real HA TTS reply): `assert failed: sdio_rx_get_buffer sdio_drv.c:670`. HA streams TTS as 2048-byte
  chunks back-to-back with no pacing, so the C6 queues up to ~30 KB; ESP-Hosted's streaming RX then grows its
  double buffer with ONE contiguous internal-DMA allocation. Internal RAM had 87 KB free but the largest block was
  ~36-47 KB and shrinking as packet pools grew -> allocation failed -> reboot ~1.5 s into the reply. The v1.5.2
  test missed it (it ran on the host sim over localhost, not through Wi-Fi). Fix: the 65 KB of big statics
  (renderer, scene, Settings rows, chime buffer) moved to PSRAM (EXT_RAM_BSS_ATTR +
  SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY): idle internal free 87 -> 160 KB, largest block 47 -> 78 KB.
  Regression test: tools/ha_emulator/replay_ha_tts.py (HA's exact _stream_tts pacing, over Wi-Fi from the HA host).
- Wi-Fi: power save re-asserted off and the negotiated link logged once associated ("net: link: ...").

## v1.5.2 (Nov 18 2026)
- Crash fix (Settings): 48-row scratch (~11.6 KB) lived on the 8 KB face-task stack -> stack-protection fault on
  every Settings section except Wi-Fi. Now a static buffer; every component builds with -Werror=frame-larger-than=3072.
- Crash fix (TTS reply): ESP-Hosted streaming RX asserted when its internal-DMA buffer couldn't grow during a reply
  burst. Internal RAM kept free for it (ALWAYSINTERNAL 4096, Wi-Fi/lwIP in PSRAM, 80 KB internal reserve), no
  per-chunk mallocs in the audio path. (RX_MAX_SIZE mode was tried and wedged the C6 link -- don't use it.)
- HA info polls (every ~30 s) answered on a side connection instead of replacing the satellite link.
- Wi-Fi RSSI is cached (RPC to the C6 off the render task; it used to block a frame for up to 5 s).
- :diag / /status "diag": restart reason, heap / PSRAM, per-task stack headroom. Console :tap/:long/:swipe.
- No toast over Settings; Delete button text red.
- Audit: no hand-written source file over 400 lines (sui_fonts.c / can_sprite.c are generated data).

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

## 2026-11-17: fw 1.5.1 touchscreen setup + Settings, open-source prep
- Removed the Orvo-Setup hotspot / captive portal / QR / `:setup` / hotspot fields in /status. Wi-Fi only on the touch screen (or `:wifi`).
- Setup wizard (Welcome, Language, Wi-Fi, Time zone, Home Assistant pairing with auto-advance, Privacy, Done; NVS orvo_scr/setup).
- Settings sections: Wi-Fi, Sound, Display (+ schedule editor), Voice (mic mute badge, wake word, privacy mode), Time, Home Assistant, About (+ licenses), Factory reset.
- Device hooks: audio_set_volume, orvo_sat_set_mic / set_wake / talk, NVS erase + restart, tz by zone id, privacy log redaction.
- LICENSE (MIT), THIRD_PARTY_NOTICES.md, README build/flash for rev1 + rev3, docs/USER_GUIDE.md, docs/screens/.
- screen_sim 138/138. rev3 + rev1 build clean. Partition table unchanged. NOT flashed, not tested on hardware.
