# Orvo

**Orvo is an open-source desk robot voice assistant for the ESP32-P4.** It is a little retro-TV
robot with an animated face, a photo frame, a calendar, a Now Playing screen, on-screen timers, animated weather and a
wake-word voice assistant ("Hey Orvo"). Everything is set up on its touch screen: no app, no account, no cloud
service required.

![Orvo TV v3 housing](cad/housings-v3/tv/renders/tv3_assembled_34.png)

| Faces | Exploded housing | Settings screen |
|---|---|---|
| ![faces](faces/face-anim/previews/demo-all-six.gif) | ![exploded](cad/housings-v3/tv/renders/tv3_exploded.png) | ![settings](firmware/docs/screens/33-settings-voice.png) |

* **Board:** Waveshare **ESP32-P4-WIFI6-Touch-LCD-4.3** (ESP32-P4 + ESP32-C6, 4.3" 480x800 touch
  screen, speaker codec, dual microphones, 32 MB flash).
* **Housing:** "Retro TV v3", printed in white and bronze PLA on any 256 mm printer (tested on a
  Bambu Lab P1S). No supports.
* **License:** MIT for everything in this repository (see [LICENSE](LICENSE)); third-party parts are
  listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Getting Started

1. **Get the parts.** A Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 board, a USB-C data cable, and a
   Home Assistant server on the same network. Optional: a 3D printer for the housing.
2. **Find your chip revision.** Plug the board's **USB TO UART** port into your computer and run:
   ```bash
   pipx install esptool
   esptool --chip esp32p4 -p /dev/ttyACM0 chip_id    # "revision v3.x" -> rev3, "v1.x" -> rev1
   ```
3. **Flash the prebuilt firmware.** Download `orvo-v1.5.12-rev3-flash.zip` (or `-rev1-`) from
   [Releases](https://github.com/OIAdmin11/orvo/releases/tag/v1.5.12), then:
   ```bash
   unzip orvo-v1.5.12-rev3-flash.zip && cd orvo-v1.5.12-rev3
   esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800 --before default_reset --after hard_reset \
     write_flash --flash_mode dio --flash_size 32MB --flash_freq 80m \
     0x2000 bootloader-rev3.bin 0x8000 partition-table.bin 0x10000 orvo-p4wifi6-v1.5.12-rev3.bin
   ```
   For rev1, use the `-rev1` names. If it won't connect, hold **BOOT**, tap **RST**, release
   **BOOT** and retry.
4. **Join Wi-Fi on the screen.** The setup wizard starts on first boot. Pick your network, type
   the password on the on-screen keyboard, and tap **Join**.
5. **Add Orvo to Home Assistant.** Go to **Settings > Devices & services**, then **Configure** the
   discovered **Wyoming Protocol** device. If it isn't listed, add **Wyoming Protocol** with the
   host and port **10700** shown on Orvo's screen. Then choose the voice assistant Orvo should use.
   For the "Hey Orvo" wake word, see [wakeword/](wakeword/). For voice pipeline setup, see
   [firmware/README.md](firmware/README.md#5-home-assistant-setup). For the optional screen, weather, timer, music
   and story packages, see [firmware/homeassistant/INSTALL.md](firmware/homeassistant/INSTALL.md).
6. **Print the housing (optional).** Print `tv3_white_plate1.3mf` and `tv3_bronze_plate1.3mf`
   (from the release or `cad/housings-v3/tv/`) in PLA with no supports, then assemble it with
   [cad/housings-v3/tv/README.md](cad/housings-v3/tv/README.md).
7. **Build from source (optional).** Install ESP-IDF v5.5.4, then for rev3:
   ```bash
   cd firmware
   idf.py set-target esp32p4
   idf.py build
   idf.py -p /dev/ttyACM0 flash monitor
   ```
   For rev1 builds, see [Build and flash](#build-and-flash).

The full on-device guide is in [firmware/docs/USER_GUIDE.md](firmware/docs/USER_GUIDE.md).

## Download

Prebuilt firmware and the print plates are on the
**[Releases page](https://github.com/OIAdmin11/orvo/releases)**. Updates are manual: download the
new release and flash it over USB. There is no over-the-air update.

## Repository layout

| Folder | What's in it |
|---|---|
| [`firmware/`](firmware/) | ESP-IDF firmware (C), prebuilt `rev1` / `rev3` images, server-side config, PC simulators and tests, user guide and screenshots |
| [`cad/`](cad/) | Parametric build123d (Python) housings: STEP, STL, 3MF plates, renders. Current design in `cad/housings-v3/`, older ones in `cad/archive/` |
| [`faces/`](faces/) | Face designs (generators, SVG, PNG sheets) and the standalone face animation demo |
| [`wakeword/`](wakeword/) | The "Hey Orvo" wake word model, its metrics and the training script |
| [`tools/`](tools/) | Small helper projects (audio bring-up test, source splitter) |
| [`docs/`](docs/) | Index of the documentation |

## Build and flash

You need **ESP-IDF v5.5.4** (or Podman/Docker with `espressif/idf:v5.5.4`). First check your chip
revision (the boot log says `chip revision: v1.x` or `v3.x`): the `rev1` and `rev3` builds are
not interchangeable.

```bash
git clone https://github.com/OIAdmin11/orvo.git && cd orvo/firmware
# rev3 chips (with Podman, no local ESP-IDF needed)
podman run --rm -v "$PWD":/project:Z -w /project docker.io/espressif/idf:v5.5.4 \
  idf.py -B build -D SDKCONFIG=build/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults" build
# rev1 chips
podman run --rm -v "$PWD":/project:Z -w /project docker.io/espressif/idf:v5.5.4 \
  idf.py -B build-rev1 -D SDKCONFIG=build-rev1/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.rev1" build
# flash (local ESP-IDF or esptool)
idf.py -B build -p /dev/ttyACM0 flash monitor
```

Flash a prebuilt image (from `firmware/prebuilt-rev3/` or the release zip) without installing
ESP-IDF:

```bash
esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800 --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_size 32MB --flash_freq 80m \
  0x2000 bootloader-rev3.bin 0x8000 partition-table.bin 0x10000 orvo-p4wifi6-v1.5.12-rev3.bin
```

If it can't connect, hold **BOOT**, tap **RST**, release **BOOT** and try again. Full details
(rev1 builds, app-only updates, Podman, the ESP32-C6 Wi-Fi firmware) are in
[firmware/README.md](firmware/README.md#3-build-and-flash).

## Print the housing

Open `cad/housings-v3/tv/tv3_white_plate1.3mf` (front and back shells) and
`cad/housings-v3/tv/tv3_bronze_plate1.3mf` (bezel, dial, feet, power pin) in your slicer.
PLA, 0.4 mm nozzle, 0.2 mm layers, 4 walls, 20% gyroid, **no supports**. Single parts are in
`stl/` and `3mf/`, STEP files in `step/`. Hardware: 4x M2.5x14 and 4x M2.5x20 screws, the
speaker that comes with the board, foam tape and a right-angle USB-C cable. Print orientation,
assembly steps and the fit check are in [cad/housings-v3/tv/README.md](cad/housings-v3/tv/README.md).

## Set up

On first boot Orvo walks you through language, Wi-Fi, time zone, pairing and privacy on its
screen ([user guide](firmware/docs/USER_GUIDE.md)). The voice side runs on your own server:
Orvo is a Wyoming voice satellite for Home Assistant, which does wake word, speech-to-text,
intents and text-to-speech. Server setup is in
[firmware/README.md](firmware/README.md#5-home-assistant-setup) and
[firmware/homeassistant/INSTALL.md](firmware/homeassistant/INSTALL.md).

## Status

Firmware **v1.5.12**. See [firmware/docs/dev/PROGRESS.md](firmware/docs/dev/PROGRESS.md) for the
change log. The wake word model is experimental (trained on synthetic voices).
