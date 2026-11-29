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

### Windows (ESP-IDF 5.5.4)

1. Install ESP-IDF **v5.5.4** with Espressif's Windows installer from [dl.espressif.com/dl/esp-idf](https://dl.espressif.com/dl/esp-idf/) (or the [offline-5.5.4 release](https://github.com/espressif/idf-installer/releases/tag/offline-5.5.4)), following the [v5.5.4 Windows guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/windows-setup.html). Keep the install path free of spaces, and let it install the USB drivers.
2. Plug into **USB TO UART** and note the port under **Device Manager → Ports**, for example `USB-Enhanced-SERIAL CH343 (COM5)`. If no port appears, install the [WCH CH343 driver](https://www.wch-ic.com/downloads/CH343SER_EXE.html) and check that your cable carries data.
3. Unzip `orvo-voice.zip` to a short path such as `C:\robot\orvo-voice`.
4. Open the **ESP-IDF 5.5.4 PowerShell** (or CMD) shortcut and run:

```bat
cd C:\robot\orvo-voice
idf.py set-target esp32p4
idf.py build
idf.py -p COM5 flash monitor
```

If flashing can't connect: hold **BOOT**, tap **RST**, release **BOOT**, then run the flash command again. The VS Code ESP-IDF extension also works; select IDF v5.5.4 in its setup.

> If you switch machines or change `sdkconfig.defaults`, delete `sdkconfig` and `build/` first, so the defaults (panel select, PSRAM, chip revision) are applied again.


### Prebuilt firmware

`prebuilt/` has the Wi-Fi build with default settings (no credentials inside; use `:wifi`):

```bash
python -m esptool --chip esp32p4 -b 460800 write_flash --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x2000 prebuilt/bootloader.bin 0x8000 prebuilt/partition-table.bin 0x10000 prebuilt/orvo.bin
```

For the rev v1.3 board (the one Orvo uses), the current firmware is `prebuilt-rev1/orvo-v1.4.0.bin`.
See `prebuilt-rev1/FLASH-v1.4.0.md`; the older bins are kept next to it.

### The ESP32-C6 (Wi-Fi) firmware

The P4 has no radio; Wi-Fi goes through the onboard ESP32-C6 running **ESP-Hosted** slave firmware
over SDIO (CLK 18, CMD 19, D0–D3 14–17, C6 reset GPIO54 active-high; same as Waveshare's
`10_wifistation` example). This build uses the same component lane as Waveshare's IDF-5.x example:
`esp_wifi_remote 0.14.5` + `esp_hosted 1.4.7`. Host and C6 firmware must match. If the boot log shows
SDIO/transport errors or a version-mismatch warning instead of `connecting to Wi-Fi`, flash the C6 with
the ESP-Hosted-MCU **1.4.x** slave image for esp32c6 (build `slave/` from the matching tag of
[espressif/esp-hosted-mcu](https://github.com/espressif/esp-hosted-mcu) with `idf.py set-target esp32c6`
and flash it through the C6's own pins / Waveshare's C6 programming header), or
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

**Status: trained here on a CPU. Experimental, and not yet tested with a real voice or the board's mic.**

`wakeword/hey_orvo.tflite` is an openWakeWord classifier (input `[1,16,96]`, the same format as the
stock models) trained on the box with `tools/wakeword/train_hey_orvo.py` in about 25 minutes, no GPU:

* 6,000 synthetic "Hey Orvo" clips from Piper's 904-speaker LibriTTS-R voice (speakers 0–799), each
  augmented twice with reverb, noise, babble and EQ. Plus 6,000 sound-alike/other-phrase negatives
  ("hey arvo", "hey bravo", "hey jarvis", "okay nabu", commands …), cut-off "Hey Or…" negatives,
  ~1.03 M windows of openWakeWord's ACAV100M negative features, and hard negatives mined from half
  of openWakeWord's validation set.
* Measured results (`wakeword/hey_orvo_metrics.json`), threshold 0.5:
  * **recall 90.6 %** on 800 clips from **held-out synthetic speakers** (800–903)
  * **0.93 false accepts per hour** on the other 5.3 h of openWakeWord's validation audio, which
    training never saw (0.75/h at threshold 0.9)
* The first attempt without the extra negatives had 5.6–9.9 false accepts/h, so it was rejected
  (`wakeword/hey_orvo_metrics_v1_rejected.json`).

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
tools/.pc/venv/bin/python tools/wakeword/train_hey_orvo.py --data tools/.pc/data --out tools/.pc/out
cp tools/.pc/out/hey_orvo.tflite wakeword/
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
tools/.pc/venv/bin/python tools/ha_emulator/run_scenarios.py --voices tools/.pc/data --wake-model wakeword/hey_orvo.tflite
```

Each scenario synthesizes your voice with Piper, streams it through the satellite, checks the face
sequence and writes `previews/voice-<name>.gif/.mp4` and `previews/voice-e2e-results.json`.
Speech-to-text and intent handling are stand-ins (the fake HA knows the sentence it synthesized and
answers with HA-style replies); everything on Orvo's side is the real code.

---

## 10. Verified vs. not verified

| Item | Status | How |
|---|---|---|
| Firmware builds for esp32p4 (Wi-Fi via C6) | **Verified** | `idf.py set-target esp32p4 build`, ESP-IDF v5.5.4 → `orvo.bin` 1.15 MB (in `prebuilt/`) |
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

### Hardware hookup (unchanged from face-anim)

Waveshare's own guide for this pairing is [4-DSI-TOUCH-A → Working with ESP32-P4](https://docs.waveshare.com/4-DSI-TOUCH-A/User-Guide-ESP32-P4). It uses the ESP32-P4-Module-DEV-KIT as its example.

1. **Ribbon (FPC):** the screen's 22-pin end goes into the display, and the 15-pin end goes into the board's **DISPLAY** (MIPI-DSI) connector. Waveshare's photo shows the contacts facing the arrows on both ends. Use the screen's matching cable: Waveshare's "MIPI-DSI-Cable" 15→22 pin.
2. **5 V power lead:** run a red/black lead from the board's **5V / GND** header pins to the screen's power connector. The screen needs 4.75–5.25 V and **at least 180 mA** ([4-DSI-TOUCH-A electrical specs](https://docs.waveshare.com/4-DSI-TOUCH-A)).
3. **USB-C** into the board's **USB TO UART** port (CH343). That port powers the board and carries the console at 115200 baud.
4. **Speaker:** the onboard NS4150B amp output (SPK header) to a small 4–8 Ω speaker. The microphone is the onboard one.

The **backlight** is not a GPIO. A controller on the screen at **I2C address 0x45, register 0x96** handles it, reached over the board's I2C bus (SDA GPIO7, SCL GPIO8, on the FPC). The BSP call `bsp_display_brightness_set()` writes it. Sources: Waveshare's guide above and the BSP's `esp32_p4_platform.c`.

### Display sources (from face-anim)

* Waveshare, [4-DSI-TOUCH-A: Working with ESP32-P4](https://docs.waveshare.com/4-DSI-TOUCH-A/User-Guide-ESP32-P4): "ESP32-P4-Module-DEV-KIT drives this screen via MIPI 2-lane", use the `waveshare/esp32_p4_platform` BSP, and the backlight is "register 0x96 of device 0x45".
* Waveshare, [4-DSI-TOUCH-A overview](https://docs.waveshare.com/4-DSI-TOUCH-A): input 4.75–5.25 V, input current ≥ 180 mA.
* BSP [`waveshare/esp32_p4_platform` 2.0.1](https://components.espressif.com/components/waveshare/esp32_p4_platform):
  * `Kconfig`: `BSP_LCD_TYPE_480_800_4_INCH_A` = "Waveshare 4-DSI-TOUCH-A Display".
  * `include/bsp/display.h`: 480×800, `BSP_LCD_MIPI_DSI_LANE_NUM 2`, 500 Mbps per lane, `BSP_MIPI_DSI_PHY_PWR_LDO_CHAN 3` ("LDO_VO3 is connected to VDD_MIPI_DPHY") at 2500 mV.
  * `include/bsp/esp32_p4_platform.h`: `BSP_LCD_BACKLIGHT`, `BSP_LCD_RST` and touch reset/INT are all `GPIO_NUM_NC`; I2C is SDA 7 / SCL 8.
  * `esp32_p4_platform.c`: the ST7701S init table for the 4-inch A panel, 30 MHz DPI clock, and the I2C 0x45/0x96 brightness write.
* Waveshare [ESP32-P4-Platform](https://github.com/waveshareteam/ESP32-P4-Platform) examples `13_Displaycolorbar` / `14_lvgl_demo_v9`: the same BSP version and `sdkconfig.defaults` base, with the ESP32-P4-Module-DEV-KIT marked supported. `docs/ESP32P4_REVISION_CONFIG.md` covers the chip-revision profiles.
* BOOT = GPIO35 (Key2), per the [board schematic](https://files.waveshare.com/wiki/ESP32-P4-Module-DEV-KIT/ESP32-P4-Module-DEV-KIT.pdf), as used in the earlier `p4-audio` project.

### Voice sources

* HA Wyoming satellite implementation: `homeassistant/components/wyoming/assist_satellite.py` (event
  flow, 5 s ping timeout, `restart_on_end`, no auto-restart after errors, 22.05 kHz TTS, `played`).
* Wyoming protocol: `wyoming` 1.11.0 (`event.py` wire format, `info.py` Satellite/Mic/Snd info).
* Waveshare ESP32-P4-Platform `10_wifistation` (esp_wifi_remote/esp_hosted lanes), `11_ethernetbasic`
  (IP101 pins), `docs/P4_C6_HOSTED_WIFI.md`; `12_I2SCodec` + the earlier `p4-audio` project (ES8311).
* openWakeWord (dscripka) feature models v0.5.1 and pre-computed ACAV100M/validation features.

## First-run setup, web dashboard and face API (fw 1.1.0-onboarding)

* **No Wi-Fi saved** (first boot, after `:forget`, or `:setup`), or **new credentials that don't
  connect within 120 s**: Orvo opens an **open** hotspot **`Orvo-Setup`** (no password; change in
  menuconfig `ORVO_SETUP_AP_PASSWORD`, 8+ chars = WPA2). Phones show the sign-in page
  automatically (captive DNS + probe redirects + DHCP option 114); otherwise open
  **http://192.168.4.1/**. Pick your network, type the password (any characters), tap *Connect*.
  The page shows the new IP and Home Assistant pairing steps; the hotspot closes ~90 s after Orvo
  gets an IP. With a screen attached, a Wi-Fi icon + QR code (scan = join the hotspot) is drawn
  bottom-right; headless, the same QR is printed on the serial console.
* **Dashboard**: http://orvo.local/ (or http://<ip>/) - status, tour, face buttons, Change Wi-Fi.
* **API** (port 80, CORS open):
  * `GET /status` -> `{"wifi":{connected,ssid,ip,rssi,connecting,last_reason,last_reason_text,provisioned},
    "setup":{hotspot,hotspot_failed,ssid,open,url},"ip","ha":{connected,streaming,timers,wyoming_port},
    "face","name","hostname","fw","uptime_s"}`
  * `GET|POST /face?e=<name>[&hold=<s>]` (also form body or JSON `{"e":"fierce","hold":5}`) - hold
    default 8 s, `0` = until the next command; `e=idle` returns to normal. Names: happy, fierce,
    sleepy, talking, drink (= drinking/readybull/ready_bull), thinking, listening, confused
    (+ aliases smile, angry, mad, sleep, tired, talk, think, listen; 0-7).
  * `GET /faces`, `GET /scan`, `POST /wifi` (ssid=..&pass=.. urlencoded), `POST /setup`.
* Console: `:face <name> [seconds]`, `:setup`; `:wifi` accepts the password quoted or unquoted.
* Voice: "make a fierce/happy/sleepy/thinking/drinking face", "look sleepy", ... are matched on the
  transcript in `components/face_core/face_intent_map.c` (rules `face-*`).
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
