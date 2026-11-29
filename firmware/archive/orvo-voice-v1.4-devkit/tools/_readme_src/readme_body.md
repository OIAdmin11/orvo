# Orvo: animated face + "Hey Orvo" Home Assistant voice assistant (ESP32-P4)

Orvo is the desk robot's face (the six idle faces from `face-anim`, unchanged) plus an Alexa-style
voice assistant that runs on **your Home Assistant**. Say **"Hey Orvo, turn on the kitchen lights"**
and Orvo pops its eyes open to listen, taps its chin while HA thinks, talks the reply with its mouth
following the real audio, and then looks happy. "Hey Orvo, good night" makes it fall asleep.

Board: Waveshare **ESP32-P4-Module-DEV-KIT** (ESP32-P4 + ESP32-C6 for Wi-Fi, ES8311 codec, onboard
mic, NS4150B speaker amp) + **4-DSI-TOUCH-A** screen. ESP-IDF **v5.5.4**.

Previews (rendered on a PC by the real firmware code talking to a fake Home Assistant, see §9):
`previews/voice-kitchen-lights.gif`, `voice-good-night.gif`, `voice-timer.gif`, `voice-coffee.gif`,
`voice-not-understood.gif` (and `.mp4` versions **with sound**), plus the two new faces
`previews/listening.gif`, `previews/confused.gif`.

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
| Timers | **thinking** 1.4 s → **happy**; when it rings: alarm beeps + **listening** "alert" → happy | |
| Lock / arm / security | fierce 2.5 s → happy | |
| Thanks / good job | happy 4 s | |

When nobody is talking to Orvo the random idle scheduler runs exactly as before (4–15 s per face,
only the six original faces). It is paused for the whole interaction and resumes afterwards. `q` /
BOOT work when idle; during a conversation they are ignored, but they do wake Orvo from a long
after-face (e.g. asleep after "good night").

---

## 3. Build and flash

### Ubuntu

```bash
# one-time: ESP-IDF v5.5.4
sudo apt install git wget flex bison gperf python3 python3-venv cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32p4
sudo usermod -aG dialout $USER     # log out/in once (serial port access)

. ~/esp/esp-idf/export.sh          # every shell
cd orvo-voice
idf.py set-target esp32p4          # first time only
idf.py menuconfig                  # optional: "Orvo voice (Home Assistant)" menu (§4)
idf.py build
idf.py -p /dev/ttyACM0 flash monitor   # or /dev/ttyUSB0
```

Then connect it to Wi-Fi from the monitor (password is masked on screen, stored in NVS on the board):

```
:wifi MyNetwork MyPassword
:wifi "Network With Spaces" MyPassword
:status
```

WATCH the log for `got IP <orvo-ip> -- Home Assistant can now reach Orvo at ...:10700`.

WINDOWS_PLACEHOLDER

### Prebuilt firmware

`prebuilt/` has the Wi-Fi build with default settings (no credentials inside; use `:wifi`):

```bash
python -m esptool --chip esp32p4 -b 460800 write_flash --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x2000 prebuilt/bootloader.bin 0x8000 prebuilt/partition-table.bin 0x10000 prebuilt/orvo.bin
```

### The ESP32-C6 (Wi-Fi) firmware

The P4 has no radio; Wi-Fi goes through the onboard ESP32-C6 running **ESP-Hosted** slave firmware
over SDIO (CLK 18, CMD 19, D0–D3 14–17, C6 reset GPIO54 active-high; same as Waveshare's
`10_wifistation` example). This build uses the same component lane as Waveshare's IDF-5.x example:
`esp_wifi_remote 0.14.5` + `esp_hosted 1.4.7`. Host and C6 firmware must match. If the boot log shows
SDIO/transport errors or a version-mismatch warning instead of `connecting to Wi-Fi`, flash the C6 with
the ESP-Hosted-MCU **1.4.x** slave image for esp32c6 (see Waveshare's `docs/P4_C6_HOSTED_WIFI.md`), or
use Ethernet (§4) meanwhile.

---

## 4. menuconfig options

**Orvo voice (Home Assistant)**

| Option | Default | |
|---|---|---|
| Network | Wi-Fi (ESP32-C6) | or **Ethernet** (onboard IP101: MDC 31, MDIO 52, reset 51, PHY addr 1, from Waveshare `11_ethernetbasic`). With Ethernet the **BOOT button is disabled** because GPIO35 is RMII TXD1; use `q` on the console. |
| Wi-Fi SSID / password | empty | prefer `:wifi` at runtime; menuconfig values live only in your local `sdkconfig` (git-ignored) |
| mDNS hostname | `orvo` | → `orvo.local` |
| Satellite name / area | `Orvo` / empty | shown in HA |
| Wyoming TCP port | 10700 | |
| Wake word Orvo asks for | `hey_orvo` | or `okay_nabu` / `hey_jarvis` placeholders. The word actually used is chosen in the HA Assist pipeline; this is a hint + boot message. |
| Wake blip | on | short two-tone blip when the wake word is heard |
| Speaker volume / mic gain | 70 % / 24 dB | |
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
2. **Install the Hey Orvo wake word.** Copy `wakeword/hey_orvo.tflite` into HA's **`/share/openwakeword/`**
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

8. **Timers** work out of the box: "Hey Orvo, set a timer for five minutes". HA sends Orvo the
   timer events; Orvo beeps and shows an alert face when it rings.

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
| `p` / `r` / `h` | pause-resume random / random now / help |
| `:wifi <ssid> <password>` | save Wi-Fi to NVS and reconnect (`"quotes"` for SSIDs with spaces) |
| `:forget` | erase saved Wi-Fi |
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

WAKE_PLACEHOLDER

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
tools/.pc/venv/bin/python tools/ha_emulator/run_scenarios.py --voices tools/.pc/data --wake-model wakeword/hey_orvo.tflite
```

Each scenario synthesizes your voice with Piper, streams it through the satellite, checks the face
sequence and writes `previews/voice-<name>.gif/.mp4` and `previews/voice-e2e-results.json`.
Speech-to-text and intent handling are stand-ins (the fake HA knows the sentence it synthesized and
answers with HA-style replies); everything on Orvo's side is the real code.

---

## 10. Verified vs. not verified

VERIFIED_PLACEHOLDER

---

## 11. File map

```
main/main.c              boot, face loop (30 fps, core 1), console commands
main/display_p4.c        BSP display + PPA rotation (from face-anim)
main/audio_p4.c          ES8311 full duplex 16 kHz on the BSP's I2C bus, speaker mute when idle
main/net.c               Wi-Fi via ESP32-C6 (esp_wifi_remote) or Ethernet IP101, NVS creds, mDNS _wyoming._tcp
main/input.c             q / 1-8 / p / r / h, ':' commands, BOOT button
main/Kconfig.projbuild   "Robot Face" + "Orvo voice (Home Assistant)" menus
components/face_core/    renderer, animator (+ listening, confused), scheduler, face_voice director,
                         face_intent_map.c  <- the pairing table
components/orvo_sat/     wy_proto.c (Wyoming codec), orvo_sat.c (satellite: server, mic, speaker, timers)
tools/sim/               orvo_sim (Linux build of the firmware logic), test_intent_map
tools/ha_emulator/       fake_ha.py, run_scenarios.py, test_audio_path.py
tools/wakeword/          train_hey_orvo.py (CPU openWakeWord training)
tools/preview/           desktop face previews (face-anim tool, + listening/confused)
wakeword/                hey_orvo.tflite + metrics (if trained)
prebuilt/                bootloader.bin, partition-table.bin, orvo.bin
previews/                GIF/MP4 previews + e2e results
```

HOOKUP_PLACEHOLDER
SOURCES_PLACEHOLDER
### Voice sources

* HA Wyoming satellite implementation: `homeassistant/components/wyoming/assist_satellite.py` (event
  flow, 5 s ping timeout, `restart_on_end`, no auto-restart after errors, 22.05 kHz TTS, `played`).
* Wyoming protocol: `wyoming` 1.11.0 (`event.py` wire format, `info.py` Satellite/Mic/Snd info).
* Waveshare ESP32-P4-Platform `10_wifistation` (esp_wifi_remote/esp_hosted lanes), `11_ethernetbasic`
  (IP101 pins), `docs/P4_C6_HOSTED_WIFI.md`; `12_I2SCodec` + the earlier `p4-audio` project (ES8311).
* openWakeWord (dscripka) feature models v0.5.1 and pre-computed ACAV100M/validation features.
