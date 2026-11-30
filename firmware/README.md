# Orvo: an animated desk robot and Home Assistant voice assistant (ESP32-P4)

Orvo is a little desk robot with an animated face, a photo frame, a calendar, a Now Playing screen
and an Alexa-style voice assistant that runs on **your own Home Assistant**. Say **"Hey Orvo, turn on
the kitchen lights"** and Orvo pops its eyes open to listen, taps its chin while Home Assistant
thinks, talks the reply with its mouth following the real audio, and then looks happy.

Everything is set up on Orvo's **touch screen**: a first-boot setup wizard (language, Wi-Fi, time
zone, Home Assistant pairing, privacy) and a swipeable **Settings** page. There is no setup hotspot,
no phone app and no account. See **[docs/USER_GUIDE.md](docs/USER_GUIDE.md)**.

* Board: Waveshare **ESP32-P4-WIFI6-Touch-LCD-4.3** (ESP32-P4 + ESP32-C6 for Wi-Fi 6, 4.3" 480x800
  MIPI-DSI touch screen, ES8311 speaker codec, ES7210 dual microphones, 32 MB flash, microSD).
* Firmware: ESP-IDF **v5.5.4**. Two builds: **rev3** (ESP32-P4 chip revision v3.x) and **rev1**
  (chip revision v1.x). They are not interchangeable; see "Which build?" below.
* License: MIT (`../LICENSE`); third-party components in `../THIRD_PARTY_NOTICES.md`.

Screens (rendered on a PC from the real UI code by `tools/screen_sim`): `docs/screens/`
(`20-26` setup wizard, `30-37` Settings sections, `1b` the mic-off badge).

---

## 1. How it works (architecture)

```
 "Hey Orvo, turn on the kitchen lights"
        |
   [ES8311 mic] --16 kHz--> Orvo (ESP32-P4) ==== Wi-Fi (ESP32-C6) / Ethernet ====> Home Assistant
                            Wyoming satellite, TCP :10700                          Wyoming integration
                            mDNS _wyoming._tcp                                       |  Assist pipeline:
                                                                                     |  openWakeWord ("hey_orvo")
   [speaker] <--reply audio-- (resampled to 16 kHz) <------------------------------  |  Whisper / HA Cloud STT
   [face]    <--events: detection, transcript, synthesize, audio, error, timers ---  |  intents -> your devices
                                                                                     |  Piper / HA Cloud TTS
```

* **Orvo is a Wyoming satellite** (the same protocol HA's own voice satellites use). It is a small
  TCP server; Home Assistant connects to it, Orvo streams its microphone continuously, and HA runs the
  whole pipeline: wake word → speech-to-text → intent → text-to-speech. The reply audio comes back
  over the same socket and Orvo plays it.
* **Wake word runs in Home Assistant** (openWakeWord add-on) with the custom `hey_orvo` model, or a
  stock placeholder (`okay_nabu`, `hey_jarvis`) until you install it.
* **No Home Assistant token** and no cloud account are needed on the robot: HA connects *to* Orvo.
  The only secrets are your Wi-Fi credentials, which are entered at runtime (`:wifi` console command,
  stored in NVS) or in `menuconfig` (stored in the git-ignored `sdkconfig`). Nothing secret is in this repo.
* **Faces follow the pipeline** through a small "face director" (`components/face_core/face_voice.c`).
  HA does not tell a Wyoming satellite which intent ran, so Orvo picks the after-reply face from what
  you said and what HA answered, plus HA's error and timer events. The whole pairing table is **one
  file**: `components/face_core/face_intent_map.c` (§6).

**Why Wyoming (and not ESPHome or the HA websocket API)?**

| Option | Verdict |
|---|---|
| **Wyoming satellite in ESP-IDF** (chosen) | Keeps the custom C face renderer, display/PPA code and the verified ES8311 setup exactly as they are. Officially supported by HA (`wyoming` integration, zeroconf discovery, timers, announcements). The protocol code is plain POSIX sockets + pthreads, so the *same* C files run on the box against the real `wyoming` Python library: the whole conversation flow is tested end to end without hardware. |
| ESPHome `voice_assistant` + `micro_wake_word` | Would need the face engine rewritten as an ESPHome external component; ESP32-P4 voice builds are still rare (community reports in 2026 of P4 mic+speaker on one board not working, and microWakeWord models failing to load before ESPHome 2026.7.3), and the 4-DSI-TOUCH-A panel would need its own `mipi_dsi` model. Possible later, more risk now. |
| On-device wake word + HA websocket `assist_pipeline/run` | Needs a long-lived HA access token on the device, a websocket/TLS client and HA's binary STT framing; more code and a secret on the robot for no benefit. |

---

## 2. Face ↔ voice pairing

| Moment / request | Face | Notes |
|---|---|---|
| Wake word heard | **listening** (new) | Eyes pop tall; ")))" sound-wave ears grow and light up with the live mic level |
| You're talking (STT streaming) | listening | |
| HA processing | **thinking** | chin tap |
| Reply playing (TTS) | **talking** | mouth driven by the real reply audio level (`face_anim_set_talk_level`) |
| Success (lights on, scenes …) | **happy** 3 s | default |
| Error / not understood / "Sorry, I couldn't …" | **confused** (new) 3.5 s | lopsided eyes, head shake, squiggle mouth, "?" |
| Good night / bedtime / lights out / turn off all the lights | **sleepy** | stays asleep until the next "Hey Orvo" (or `q` / BOOT) |
| Coffee / energy / "are you ready" / Ready Bull | **drinking** 6–7 s, then happy | |
| Weather question | normal reply faces under the **weather card** (full screen, animated) | `orvo_weather.yaml` push |
| Timers | **thinking** 1.4 s → **happy**; when it rings: chime loop + **Time's up!** card, **listening** "alert" → happy | countdown pill on every screen but Settings |
| Lock / arm / security | fierce 2.5 s → happy | |
| Thanks / good job | happy 4 s | |

When nobody is talking to Orvo the random idle scheduler runs exactly as before (4–15 s per face,
only the six original faces). It is paused for the whole interaction and resumes afterwards. `q` /
BOOT work when idle; during a conversation they are ignored, but they do wake Orvo from a long
after-face (e.g. asleep after "good night").

---

## 3. Build and flash

### Which build? (rev3 or rev1)

The ESP32-P4 comes in two silicon revisions that need different firmware. Find yours once:

```bash
pipx install esptool        # or: python3 -m pip install --user esptool
esptool --chip esp32p4 -p /dev/ttyACM0 chip_id     # look for "Chip is ESP32-P4 (revision v3.1)" or "v1.3"
```

* revision **v3.x** -> **rev3** build (`sdkconfig.defaults`)
* revision **v1.x** -> **rev1** build (`sdkconfig.defaults` + `sdkconfig.defaults.rev1`)

Flashing the wrong one gives a boot loop (`chip revision` error in the log); just flash the other.
Use the board's **USB TO UART** port (`/dev/ttyACM0` or `/dev/ttyUSB0` on Linux, `COMx` on Windows).

### Build with Podman (no local ESP-IDF needed)

```bash
cd orvo/firmware
# rev3
podman run --rm -v "$PWD":/project:Z -w /project docker.io/espressif/idf:v5.5.4 \
  idf.py -B build -D SDKCONFIG=build/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults" build
# rev1
podman run --rm -v "$PWD":/project:Z -w /project docker.io/espressif/idf:v5.5.4 \
  idf.py -B build-rev1 -D SDKCONFIG=build-rev1/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.rev1" build
```

### Build with a local ESP-IDF (Linux / macOS)

```bash
# one-time
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32p4
sudo usermod -aG dialout $USER     # Linux: log out/in once (serial port access)

# every shell
. ~/esp/esp-idf/export.sh
cd orvo/firmware
idf.py -B build -D SDKCONFIG=build/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults" build                                   # rev3
idf.py -B build-rev1 -D SDKCONFIG=build-rev1/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.rev1" build  # rev1
```

Windows: install ESP-IDF **v5.5.4** with Espressif's installer
([v5.5.4 Windows guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/windows-setup.html)),
open the *ESP-IDF 5.5.4 PowerShell* and run the same `idf.py` lines (the port is `COMx`).

> If you change `sdkconfig.defaults*`, delete `build/sdkconfig` (or `build-rev1/sdkconfig`) so the
> defaults are applied again.

### Flash

From a build (replace the port; `build-rev1` for rev1):

```bash
idf.py -B build -p /dev/ttyACM0 flash monitor
```

Prebuilt firmware (`prebuilt-rev3/` or `prebuilt-rev1/`, see `SHA256SUMS` in each), full flash
(first time, or when the partition table changed):

```bash
cd prebuilt-rev3     # or prebuilt-rev1 (and use the -rev1 file names)
esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800 --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_size 32MB --flash_freq 80m \
  0x2000 bootloader-rev3.bin 0x8000 partition-table.bin 0x10000 orvo-p4wifi6-v1.5.12-rev3.bin
```

App-only update (keeps Wi-Fi, settings and pairing, which live in NVS; fine as long as the
partition table did not change between versions):

```bash
esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800 write_flash 0x10000 orvo-p4wifi6-v1.5.12-rev3.bin
```

Flashing with Podman instead of a local esptool:

```bash
podman run --rm -it --device /dev/ttyACM0 --group-add keep-groups -v "$PWD":/fw:Z -w /fw \
  docker.io/espressif/idf:v5.5.4 esptool.py --chip esp32p4 -p /dev/ttyACM0 -b 460800 write_flash 0x10000 orvo-p4wifi6-v1.5.12-rev3.bin
```

If it can't connect: hold **BOOT**, tap **RST**, release **BOOT**, and run the command again.
Updates are published on GitHub as new prebuilt files; there is no over-the-air update.

Partition table (`partitions.csv`): `nvs` 0x9000 (24 KB: Wi-Fi, settings, setup flag),
`phy_init` 0xf000, `factory` app 0x10000 (6 MB), `photos` FAT 0x610000 (the internal photo store
used when no microSD card is inserted).

### After flashing

Orvo starts the setup wizard on its screen (see `docs/USER_GUIDE.md`). Developers can also put it
on Wi-Fi from the serial console (password is masked, stored in NVS):

```
:wifi MyNetwork MyPassword
:wifi "Network With Spaces" MyPassword
:status
```

### The ESP32-C6 (Wi-Fi) firmware

The P4 has no radio; Wi-Fi goes through the onboard ESP32-C6 running **ESP-Hosted** slave firmware
over SDIO. This build uses `esp_wifi_remote 0.14.5` + `esp_hosted 1.4.7`; host and C6 firmware must
match. If the boot log shows SDIO/transport errors or a version-mismatch warning instead of
`connecting to Wi-Fi`, flash the C6 with the ESP-Hosted-MCU **1.4.x** slave image for esp32c6 (build
`slave/` from the matching tag of [espressif/esp-hosted-mcu](https://github.com/espressif/esp-hosted-mcu)
with `idf.py set-target esp32c6`).

---

## 4. menuconfig options

**Orvo voice (Home Assistant)**

| Option | Default | |
|---|---|---|
| Network | Wi-Fi (ESP32-C6) | or **Ethernet** (onboard IP101: MDC 31, MDIO 52, reset 51, PHY addr 1, from Waveshare `11_ethernetbasic`). With Ethernet the **BOOT button is disabled** because GPIO35 is RMII TXD1; use `q` on the console. |
| Wi-Fi SSID / password | empty | leave empty: Wi-Fi is set up on the touch screen (or `:wifi`). Values set here are baked into your binary, never commit or publish them |
| Source code URL | `https://github.com/OIAdmin11/orvo` | shown in Settings > About; change it if you build from a fork |
| mDNS hostname | `orvo` | → `orvo.local` |
| Satellite name / area | `Orvo` / empty | shown in HA |
| Wyoming TCP port | 10700 | |
| Wake word Orvo asks for | `hey_orvo` | or `okay_nabu` / `hey_jarvis` placeholders. The word actually used is chosen in the HA Assist pipeline; this is a hint + boot message. |
| Wake blip | on | short two-tone blip when the wake word is heard |
| Speaker volume / mic gain | 70 % / 24 dB | the volume is then set in Settings > Sound |
| Reply audio buffer | 30 s | PSRAM |

**Robot Face** (from face-anim): dwell min/max (4–15 s), fps, start face, auto-start, rotation 90/270,
BOOT GPIO, backlight %, fps log.

---

## 5. Home Assistant setup

Works with HA OS / Supervised (add-ons) or Container/Core (run the same Wyoming services in Docker).

1. **Install the voice services** — *Settings → Add-ons → Add-on store*:
   * **openWakeWord** (wake word)
   * **Whisper** (local speech-to-text) — or use **Home Assistant Cloud** STT if you have Nabu Casa
   * **Piper** (local text-to-speech) — or HA Cloud TTS
   Start each one. HA discovers them: *Settings → Devices & services* → **Configure** on each
   "Wyoming Protocol" card.
2. **Install the Hey Orvo wake word.** Copy `../wakeword/hey_orvo.tflite` into HA's **`/share/openwakeword/`**
   folder (Samba share `share`, the File editor or SSH add-on; create the folder if needed), then
   **restart the openWakeWord add-on**. `hey_orvo` now shows up as a wake word option.
   Docker: mount the folder as `--custom-model-dir /custom` on `rhasspy/wyoming-openwakeword`.
3. **Create an assistant** — *Settings → Voice assistants → Add assistant*:
   * Conversation agent: *Home Assistant* · Speech-to-text: *Whisper* (or HA Cloud) · Text-to-speech: *Piper* (or HA Cloud)
   * **Streaming wake word**: engine *openWakeWord*, wake word **hey_orvo** (or *okay_nabu* until the
     model is installed). If the section isn't visible, open the **⋮** menu in the assistant dialog and
     choose *Add streaming wake word*.
4. **Add Orvo.** Power it on with Wi-Fi configured: HA shows **Discovered: Orvo (Wyoming Protocol)**
   under *Settings → Devices & services* → **Configure**. If it doesn't appear: *Add integration →
   Wyoming Protocol*, host `orvo.local` (or its IP from the log), port `10700`.
   On Orvo's device page set **Assistant** to the one from step 3 (also: volume, noise suppression,
   auto gain). Orvo's log prints `Home Assistant connected from …` then `run-pipeline`.
5. **Expose your devices** — *Settings → Voice assistants → Expose* tab: expose the lights/switches
   you want to control, and put them in **areas** (a "Kitchen" area with the kitchen lights makes
   "turn on the kitchen lights" work).
6. **"Good night" (sleepy face).** HA has no built-in "good night", so add an automation with a
   sentence trigger (*Settings → Automations → Create → Edit in YAML*):

```yaml
alias: Orvo good night
triggers:
  - trigger: conversation
    command:
      - "good night"
      - "goodnight"
      - "bedtime"
      - "lights out"
actions:
  - action: light.turn_off
    target:
      entity_id: all
  - set_conversation_response: "Good night! I turned off all the lights."
mode: single
```

7. **Ready Bull easter egg (drinking face).** Same pattern:

```yaml
alias: Orvo ready bull
triggers:
  - trigger: conversation
    command: ["are you ready", "ready bull", "get ready"]
actions:
  - set_conversation_response: "Always. Ready Bull gives me wiiings!"
```

8. **Timers** work out of the box: "Hey Orvo, set a timer for five minutes". The countdown shows
   at the top left of every screen ([8](docs/screens/8-timer-countdown.png)). When it is done Orvo
   chimes and shows **Time's up!** ([8b](docs/screens/8b-timer-done.png)) until you tap **Dismiss**,
   say "Hey Orvo", or say "Hey Orvo, dismiss the timer" (5 minutes at most). Optional:
   `homeassistant/packages/orvo_timer.yaml` answers the dismiss phrases with "Okay.".
9. **Weather card**: "Hey Orvo, what's the weather?" / "will it rain tomorrow?" shows an animated
   weather scene with the temperature, high / low and a forecast strip while Orvo answers, then
   12 s more; tap to close ([14](docs/screens/14-weather-sunny.png),
   [storm](docs/screens/14-weather-thunderstorm.png), [days](docs/screens/14-weather-week.png)).
   Needs `homeassistant/packages/orvo_weather.yaml`, which pushes the weather to Orvo
   (`POST /weather`, every 10 min); see `homeassistant/INSTALL.md`.

Test it: "Hey Orvo" → listening face + blip → "turn on the kitchen lights" → thinking → reply → happy.

---

## 6. Changing which face goes with what

Edit **`components/face_core/face_intent_map.c`** only. Each rule is
`{tag, where-to-look, "pattern|pattern|…", face while speaking, {{face, seconds}, …}}`; first match wins,
seconds = 0 means "stay until the next Hey Orvo". Matching is case-insensitive substring on the
transcript (what you said) and/or the response (what HA said). The same file sets the face for each
pipeline moment (wake, listening, processing, speaking, success, error, timers) and the safety
timeouts. Check your edits on the PC:

```bash
tools/sim/build.sh && tools/sim/test_intent_map     # prints which rule/face each sample phrase gets
```

---

## 7. Console

| Key / command | Action |
|---|---|
| `q` or **BOOT** | next idle face (BOOT disabled with Ethernet) |
| `1`…`6` | jump to happy, fierce, sleepy, talking, drinking, thinking; `7` listening, `8` confused (preview) |
| `:ramble [now\|off\|rarely\|sometimes\|often]` | stories: tell one now / how often (bare = status) |
| `:quiet [on\|off]` | quiet mode: no voice, chimes, music or stories (wake word still listens) |
| `p` / `r` / `h` | pause-resume random / random now / help |
| `:wifi <ssid> <password>` | save Wi-Fi to NVS and reconnect (`"quotes"` for SSIDs with spaces) |
| `:forget` | erase saved Wi-Fi (the screen opens Settings > Wi-Fi) |
| `:status` | network + Home Assistant status |

Typical log of one interaction:

```
I wyoming: Home Assistant connected from 192.0.2.10
I wyoming: -> run-pipeline (wake -> tts, restart_on_end)
I wyoming: <- detection
I voice: expression -> listening (wake word)
I wyoming:    you said: "turn on the kitchen lights"
I voice: expression -> thinking (processing)
I wyoming:    reply: "Turned on the lights."
I voice: expression -> talking (speaking)
I wyoming: -> played
I voice: expression -> happy (success)
```

---

## 8. Wake word "Hey Orvo"

**Status: trained here on a CPU. Experimental, and not yet tested with a real voice or the board's mic.**

`../wakeword/hey_orvo.tflite` is an openWakeWord classifier (input `[1,16,96]`, the same format as the
stock models) trained on a PC with `../wakeword/train_hey_orvo.py` in about 25 minutes, no GPU:

* 6,000 synthetic "Hey Orvo" clips from Piper's 904-speaker LibriTTS-R voice (speakers 0–799), each
  augmented twice with reverb, noise, babble and EQ. Plus 6,000 sound-alike/other-phrase negatives
  ("hey arvo", "hey bravo", "hey jarvis", "okay nabu", commands …), cut-off "Hey Or…" negatives,
  ~1.03 M windows of openWakeWord's ACAV100M negative features, and hard negatives mined from half
  of openWakeWord's validation set.
* Measured results (`../wakeword/hey_orvo_metrics.json`), threshold 0.5:
  * **recall 90.6 %** on 800 clips from **held-out synthetic speakers** (800–903)
  * **0.93 false accepts per hour** on the other 5.3 h of openWakeWord's validation audio, which
    training never saw (0.75/h at threshold 0.9)
* The first attempt without the extra negatives had 5.6–9.9 false accepts/h, so it was rejected
  (`../wakeword/hey_orvo_metrics_v1_rejected.json`).

What that means: it should wake on "Hey Orvo", but it was tested only on synthetic voices. Real
voices, accents and the actual room are untested, and its false-wake rate is higher than the stock
models (which target well under 0.5/h). If it misfires:

* raise the openWakeWord add-on's `threshold` option (default 0.5); try 0.7–0.9.
* or retrain with recordings of your own voice (below), or
* use a stock placeholder: choose **okay_nabu** or **hey_jarvis** as the pipeline's streaming wake
  word (and `Wake word Orvo asks for` in menuconfig, which is only a hint).

**Retrain / improve** (Ubuntu or WSL; about 4 GB of disk and 30 minutes):

```bash
WITH_TF=1 WITH_TRAINING_DATA=1 tools/setup_pc_tests.sh
# optional: 3 more ACAV slices from deeper in the 17 GB file (more varied negatives), see the
# acav_slice*.raw note in train_hey_orvo.py
tools/.pc/venv/bin/python ../wakeword/train_hey_orvo.py --data tools/.pc/data --out tools/.pc/out
cp tools/.pc/out/hey_orvo.tflite ../wakeword/
```

Best improvement: record 50–200 real "Hey Orvo"s (you and family, at desk distance, 16 kHz WAV)
and add them to the positives. Alternatives: openWakeWord's Colab "automatic model training"
notebook (GPU, full 2,000 h negative set) gives a stronger model with the same file format.


---

## 9. Testing on a PC (no hardware)

The firmware's portable parts (`face_core`, `face_voice`, `orvo_sat`) compile on Linux into
`tools/sim/orvo_sim`, a real Wyoming satellite whose "mic" plays a WAV and whose "speaker" records.
`tools/ha_emulator/fake_ha.py` plays Home Assistant using the official `wyoming` library and mirrors
the event order of HA's `wyoming/assist_satellite.py` (run-satellite, describe/info, ping/pong every
2 s, detect → detection → transcribe → voice-started/stopped → transcript → synthesize → audio-start/
chunks/stop at 22.05 kHz → wait for played, timers, restart).

```bash
. ~/esp/esp-idf/export.sh            # only for the cJSON source path (or set CJSON_DIR)
tools/setup_pc_tests.sh              # venv + Piper voices + openWakeWord feature models -> tools/.pc
tools/sim/build.sh
tools/.pc/venv/bin/python tools/ha_emulator/run_scenarios.py --voices tools/.pc/data
tools/.pc/venv/bin/python tools/ha_emulator/test_audio_path.py
# with the real wake word model (needs WITH_TF=1 tools/setup_pc_tests.sh):
tools/.pc/venv/bin/python tools/ha_emulator/run_scenarios.py --voices tools/.pc/data --wake-model ../wakeword/hey_orvo.tflite
```

Each scenario synthesizes your voice with Piper, streams it through the satellite, checks the face
sequence and writes `previews/voice-<name>.gif/.mp4` and `previews/voice-e2e-results.json`.
Speech-to-text and intent handling are stand-ins (the fake HA knows the sentence it synthesized and
answers with HA-style replies); everything on Orvo's side is the real code.

---

## 10. Verified vs. not verified

| Item | Status | How |
|---|---|---|
| Setup wizard + Settings (touch flow, keyboard, every section, factory-reset confirm) | **Verified in simulation** | `tools/screen_sim` runs the real UI code: `./screen_sim test` 138/138; stills in `docs/screens/` |
| Settings take effect on the device (volume, brightness, mic mute, wake word, privacy, time zone, factory reset) | Not verified on hardware | Builds for rev3 + rev1; code paths not run on a board yet |
| Wake word off + tap the face to talk | Not verified | Sends a Wyoming `run-pipeline` from `asr`; needs a real Home Assistant test |
| Firmware builds for esp32p4 (Wi-Fi via C6) | **Verified** | `idf.py set-target esp32p4 build`, ESP-IDF v5.5.4 → `orvo.bin` ≈2.3 MB (in `prebuilt-rev3/`, `prebuilt-rev1/`) |
| Ethernet variant builds | **Verified** | `ORVO_NET_ETHERNET=y` build, ≈1.0 MB |
| Wyoming protocol vs a HA-style client (describe/info, ping/pong, run-pipeline, detect → transcribe → synthesize → played, timers, re-arm after errors) | **Verified in simulation** | `orvo_sim` (the firmware's satellite + face logic compiled for Linux) vs `fake_ha.py` (wyoming 1.11.0 library): 5/5 scenarios PASS |
| Face pairing (lights → happy, good night → sleepy, timer → thinking/happy + alarm listening, not understood → confused, coffee → drinking) | **Verified in simulation** | Face sequences checked in each scenario; `test_intent_map` 12/12 |
| Audio path (mic stream out, TTS 22.05 kHz in → resample → speaker, `played` timing) | **Verified in simulation** | `test_audio_path.py`: correlation 0.99996 |
| "Hey Orvo" model detects the phrase on Orvo's streamed audio | **Verified on synthetic voices** | 5/5 scenarios PASS with the real tflite model instead of scripted wake (held-out speaker 850, score 1.0, fires ≈70–95 ms after the phrase ends); previews in `previews/realwake/` |
| Wake model false-accept rate | **Measured, synthetic/benchmark only** | 0.93 FA/h at 0.5, 0.75 FA/h at 0.9 on 5.35 h unseen audio; recall 0.906 on held-out synthetic speakers |
| Wake model with *your* voice and room | Not verified | Needs a real test; fall back to `ok_nabu` if it misfires |
| ESP32-C6 hosted firmware compatibility (esp_hosted 1.4.x) | Not verified | If Wi-Fi fails to start, flash the C6 slave from esp_hosted 1.4.x (see §3) or use Ethernet |
| Real Wi-Fi / Ethernet link, mDNS discovery by real HA | Not verified | Code paths built, not run on hardware |
| ES8311 full duplex on the BSP I2C bus, real mic level / gain, speaker volume | Not verified | Defaults: mic gain 24 dB, volume 70 – tune in menuconfig |
| Real HA pipeline (Whisper / HA Cloud STT, real intents, Piper) | Not verified | Emulator stands in for STT/intent |
| P4 CPU/memory headroom with display + audio + network together | Not verified | |


---

## 11. File map

```
main/main.c              boot, face loop (30 fps, core 1), console commands
main/display_p4.c        BSP display + PPA rotation (from face-anim)
main/audio_p4.c          ES8311 full duplex 16 kHz on the BSP's I2C bus, speaker mute when idle
main/net.c               Wi-Fi via ESP32-C6 (esp_wifi_remote) or Ethernet IP101, NVS creds, scan, mDNS _wyoming._tcp
main/screen_app.c        screen modes, touch, setup wizard + Settings glue (applies + saves every setting)
main/portal.c, portal.html   web dashboard + HTTP API
components/screen_ui/    portable UI: modes, photos, calendar, music, sui_settings.c + sui_prefs.inc (Settings, setup wizard)
tools/screen_sim/        PC simulator + tests + PNG stills of the UI (docs/screens/)
docs/USER_GUIDE.md       setup + settings guide for users
main/input.c             q / 1-8 / p / r / h, ':' commands, BOOT button
main/Kconfig.projbuild   "Robot Face" + "Orvo voice (Home Assistant)" menus
components/face_core/    renderer, animator (+ listening, confused), scheduler, face_voice director,
                         face_intent_map.c  <- the pairing table
components/orvo_sat/     wy_proto.c (Wyoming codec), orvo_sat.c (satellite: server, mic, speaker, timers)
tools/sim/               orvo_sim (Linux build of the firmware logic), test_intent_map
tools/ha_emulator/       fake_ha.py, run_scenarios.py, test_audio_path.py
../wakeword/             train_hey_orvo.py (CPU openWakeWord training), model + metrics
tools/preview/           desktop face previews (face-anim tool, + listening/confused)
prebuilt-rev3/, -rev1/   bootloader, partition table, app + SHA256SUMS (rev3 / rev1 chips)
previews/                GIF/MP4 previews + e2e results
```

### Hardware

The ESP32-P4-WIFI6-Touch-LCD-4.3 is a single board with the screen, touch, microphones, speaker
codec and the ESP32-C6 on it; plug a small 8 ohm speaker into the speaker connector and power it
from USB-C. Pin maps come from the Waveshare board support package
(`waveshare/esp32_p4_wifi6_touch_lcd_4_3`); board notes and the port from the older dev kit are in
`docs/dev/PORT_PLAN.md`.

### Voice sources

* HA Wyoming satellite implementation: `homeassistant/components/wyoming/assist_satellite.py` (event
  flow, 5 s ping timeout, `restart_on_end`, no auto-restart after errors, 22.05 kHz TTS, `played`).
* Wyoming protocol: `wyoming` 1.11.0 (`event.py` wire format, `info.py` Satellite/Mic/Snd info).
* Waveshare ESP32-P4-Platform `10_wifistation` (esp_wifi_remote/esp_hosted lanes), `11_ethernetbasic`
  (IP101 pins), `docs/P4_C6_HOSTED_WIFI.md`; `12_I2SCodec` + the earlier `p4-audio` project (ES8311).
* openWakeWord (dscripka) feature models v0.5.1 and pre-computed ACAV100M/validation features.

## Setup wizard, Settings and the web dashboard (fw 1.5.1)

* **First boot / after a factory reset**, Orvo's screen runs the setup wizard: Welcome -> Language
  -> Wi-Fi (scan, pick, on-screen keyboard, hidden networks) -> Time zone (default
  America/Chicago, time from the internet) -> Home Assistant pairing (IP and port 10700 shown big;
  moves on by itself when Home Assistant connects, or Skip) -> Privacy -> Done. A
  `setup` flag in NVS (`orvo_scr/setup`) remembers it finished; an Orvo updated from an older
  firmware that already has Wi-Fi counts as set up.
* **Settings**: swipe left from Calendar / Now Playing, the gear in the quick menu, the console
  `:screen settings`, or `GET /screen?mode=settings`. Sections: Wi-Fi, Sound, Display, Voice,
  Time, Home Assistant, About, Factory reset. Every change is applied at once and saved in NVS
  (`orvo_scr/cfg`). Details: `docs/USER_GUIDE.md`.
* There is **no setup hotspot or captive portal** (removed in 1.5.1). Without a touch screen, use
  `:wifi` on the serial console.
* **Dashboard**: http://orvo.local/ (or http://<ip>/) - status, tour (`?tour`), face buttons,
  screen modes, schedule, photos, music.
* **API** (port 80, CORS open):
  * `GET /status` -> `{"wifi":{connected,ssid,ip,rssi,connecting,last_reason,last_reason_text,provisioned},
    "ip","ha":{connected,streaming,timers,wyoming_port},"face","name","hostname","fw","uptime_s"}`
  * `GET /screen` -> mode info plus `setup_done`, `mic_off`, `privacy`.
  * `GET|POST /screen/config` -> settings JSON, including `volume` (0-100), `wake_word`, `mic_off`,
    `privacy`, `tz_name` (e.g. `America/Chicago`) or `tz` (any POSIX TZ rule), `language`.
  * `GET|POST /face?e=<name>[&hold=<s>]` (also form body or JSON `{"e":"fierce","hold":5}`) - hold
    default 8 s, `0` = until the next command; `e=idle` returns to normal.
  * `GET /faces`.
* Console: `:face <name> [seconds]`, `:wifi`, `:forget`, `:screen <mode>`, `:status`.
* Home Assistant example (`configuration.yaml`):
  `rest_command: orvo_face: {url: "http://orvo.local/face?e={{ face }}&hold={{ hold | default(8) }}", method: GET}`

## Screen modes: photos, calendar, touch, schedules (fw 1.3.0)

User guide: [docs/USER_GUIDE.md](docs/USER_GUIDE.md). Mockups (rendered by the real firmware drawing
code in `tools/screen_sim`) are in [docs/screens/](docs/screens/). Smart-home files and install steps
are in [homeassistant/INSTALL.md](homeassistant/INSTALL.md).

**Code**
- `components/screen_ui/`: portable C, no ESP-IDF. Mode manager, schedule, gestures, calendar
  parser, glass UI drawing (SDF shapes, frosted blur, Nunito fonts), slideshow (crossfade + Ken
  Burns) and the compositor. Unit tests: `tools/screen_sim/screen_sim test` (28 checks).
- `main/screen_app.c`: device glue.
  - Command queue into the render task, status snapshot.
  - Settings as JSON in NVS (`orvo_scr/cfg`).
  - SNTP + POSIX TZ.
  - Tasks: photo loader, GT911 touch poller (16 ms, portrait→landscape), chime worker.
  - Voice tap: the on-device transcript fallback.
- `main/photos.c`
  - Storage: microSD at `/sdcard/orvo/photos`. The SDMMC host is shared with the ESP-Hosted link,
    so the init wrapper tolerates INVALID_STATE and deinit is a no-op. Without a card it uses the
    flash FAT partition `photos` (0x610000, 9.9 MB, wear-levelled).
  - Decoding: hardware JPEG. 880x528 decodes straight into the slot; other sizes are cover-scaled on the CPU.
- `main/portal.c`: endpoints below. `main/portal.html`: dashboard cards for screen, photos,
  slideshow, calendars and schedule.

**API** (no auth, LAN only, same model as `/face`)

| Endpoint | |
|---|---|
| `GET /screen` | status JSON (mode, target, pinned, paused, override, schedule, photos, calendar) |
| `POST /screen?mode=face\|photos\|calendar\|normal[&pin=1][&for=<s>][&src=voice]` | switch |
| `POST /screen?action=next\|prev\|pause\|resume\|toggle_pause\|pin\|unpin\|clear` | control |
| `GET/POST /screen/config` | settings JSON (partial updates OK); rules: `{on, days(bitmask Sun=1), start "HH:MM", end, mode}` |
| `POST /calendar` | `{now, calendars:[{id,name,color?}], events:[{cal,summary,start,end,location}]}` (ISO 8601 or dates) |
| `GET /calendar` | what Orvo has |
| `POST /weather` | `{cond, temp, unit, night?, humidity?, wind?, wind_unit?, hourly:[...], daily:[...]}` (weather.get_forecasts items) |
| `GET /weather` | `{valid, condition, temp, unit, age_s, hours, days, showing}` |
| `GET /photos`, `POST /photos?name=` (raw JPEG ≤ 6 MB), `POST /photos/delete?name=` (`*` = all), `GET /photo?name=`, `POST /photos/show?name=` | photo library |

Console: `:screen`, `:screen config`, `:screen calendar pin`, `:screen next`, `:screen clear`.

**Priority** (highest first):
1. a voice conversation → face
2. a short hold after the conversation (0.9 s after a request, otherwise 8 s)
3. a manual choice (touch / voice / remote), until the next schedule boundary; unpinned calendar times out
4. a schedule rule
5. the idle slideshow
6. the face

## Music & audiobooks through Orvo's speaker + Now Playing screen (fw 1.4.0)

Orvo is a **Sendspin** player for Music Assistant. It uses the official ESP-IDF library
`sendspin/sendspin-cpp` 0.9.5 with the player, controller, metadata and artwork roles; the opus,
color, visualizer and source roles are disabled in `sdkconfig.defaults`. Setup:
[homeassistant/music/MUSIC_SETUP.md](homeassistant/music/MUSIC_SETUP.md). Flash: `prebuilt-rev1/FLASH-v1.4.0.md`.

**Code**
- `components/orvo_music/`: C API over sendspin-cpp (`orvo_music.h`).
  - **Discovery:** mDNS `_sendspin._tcp` on port 8928, path `/sendspin`. The server connects to
    Orvo. The library's control port is 32771, because 32769 is taken by the portal's httpd.
  - **Pairing:** guest access (unpaired) is on by default. With it off, the pairing token
    (`SP:…`) is shown on Orvo's page.
  - **Persistence:** NVS `orvo_music`, settings in `orvo_mcfg`.
  - **Audio:** formats are FLAC and PCM, mono, 48 kHz, 16-bit, so the server resamples and
    downmixes. `orvo_music_dsp.c` decimates 48 → 16 kHz with a 95-tap Blackman FIR (7.2 kHz
    cutoff) and applies a v² volume curve with a 4 ms ramp. Frames are reported as played with an
    estimated output latency of 90 ms.
  - **Speaker sharing** (`audio_p4.c`): music is the lowest-priority user. Voice replies and
    chimes preempt it via `audio_music_release` in `audio_spk_begin`. The music writer re-acquires
    the speaker for every slice and gives it back after 350 ms of silence.
  - **Conversation:** `orvo_music_set_conversation()` sends PAUSE when the server supports it,
    otherwise it mutes locally. It resumes 1.2 s after the conversation ends, unless the
    transcript said pause/stop/quiet (`orvo_music_note_transcript`). The setting
    `on_voice: "mute"` only mutes.
  - **Cover art:** JPEG 280×280, up to 128 KB, double-buffered in PSRAM, decoded by the HW JPEG
    engine (`photos_decode_jpeg`) in the photo-loader task.
- `components/screen_ui/sui_music.c`: the Now Playing view (4th mode, `SUI_MODE_MUSIC`).
  - The backdrop is a blurred cover. The cover has a shadow, and a glass card holds the
    title/artist or chapter/author/book.
  - Progress: songs show the elapsed time, books the time remaining.
  - Controls: ⏮ ⏯ ⏭, plus ±30 s for books, and a volume pill.
  - Partial live updates (progress + EQ bars) run at about 15 fps.
  - Mode logic (`sui_mode.c`):
    - A music start acts like a manual choice (src `music`). It stops at a schedule boundary,
      when the music has been idle for `music_linger_s` (default 120 s), or when you swipe it
      away (lasts for the rest of that session).
    - A 📌 pinned screen blocks auto-show.
    - A `music` schedule rule shows Now Playing only while something plays.
    - Carousel: Photos ← Face → Calendar → Music.
- `main/music_app.c`: start-up, JSON status/commands/settings. `main/screen_app.c` feeds
  `sui_music_t` from `orvo_music_get()` every frame.
- Tests: `tools/screen_sim/screen_sim test` (55 checks, including Now Playing logic, hit tests, the
  resampler response and the volume ramp). Stills: `docs/screens/9*.png`. Video:
  `docs/screens/orvo-now-playing-story.mp4` (`screen_sim music-story`).

**API**

| Endpoint | |
|---|---|
| `GET /music` | player JSON (connected, playing, kind music/audiobook, title, artist, album, position_s, duration_s, volume, can{pause,next,previous,seek}) |
| `POST /music` `cmd=play\|pause\|toggle\|stop\|next\|prev\|seek&arg=±s\|volume&arg=0..100\|volume_step\|mute` (or JSON `{cmd,arg}`) | control |
| `GET/POST /music/config` | `{on_voice:"pause"\|"mute", guest_access, start_volume}` (+ `pairing_token` on GET) |
| `GET /music/art` | current cover JPEG (404 = none) |
| `POST /screen?mode=music` | show Now Playing; `/screen/config` adds `music_auto`, `music_linger_s` |

Console: `:music`, `:music config`, `:music pause`, `:music volume 40`, `:music seek -30`, `:screen music`.

Smart-home side: `packages/orvo_music.yaml` targets `input_text.orvo_music_player`; empty means
`media_player.orvo`, Orvo's own player. It adds `script.orvo_music_control` and phrases for
pause/resume/skip/±seconds/volume.

## Stories and quiet mode (fw 1.5.5, built-in stories since 1.5.8)

**Stories.** Now and then, only while nobody is using him, Orvo tells a short (30-45 s), kid-friendly goofy story
like a playful old buddy (puns, "boing", giggles), with his normal talking face, just like any reply. Settings > Voice > Stories:
Off / Rarely (2-4 h) / Sometimes (45-90 min, default) / Often (15-30 min); **Quiet at night** (22:00-08:00) on by
default; **Tell me one now**. The 40 stories are built into the firmware (`components/screen_ui/sui_stories_*.c`,
in flash) and come from a shuffle bag saved in NVS, so none repeats until he has told them all. No AI and no
tokens: Orvo sends the story's words to the local-only webhook `orvo_ramble` on the HA host that's connected to
him (no token on Orvo), and `homeassistant/packages/orvo_ramble.yaml` says them with `assist_satellite.announce`
through the pipeline's text-to-speech (Piper, local and free). Phrases: "tell me a story" (Orvo answers
"story time!" and starts one as soon as he has finished talking), "stop rambling", "start rambling".

**Quiet mode.** One tap on the speaker button at the bottom left of the face (or Settings > Sound > Quiet
mode, "Orvo, be quiet" / "unmute", `:quiet on|off`, `POST /screen/config {"quiet":true}`). The speaker plays
silence at the normal pace with the amp off, so replies still finish normally and the face still talks; no
chimes, timer beeps, music or stories. The wake word keeps listening. Saved in NVS. HA phrases:
`homeassistant/packages/orvo_quiet.yaml` (`rest_command.orvo_quiet` with `on: true/false` for routines).
