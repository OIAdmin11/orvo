# Orvo port: Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 (all-in-one)

Status (2026-11-17): **compiles for both chip revisions, untested on hardware** (board not received yet).
Original dev-kit firmware is untouched in `../orvo-voice/`. Housing CAD is untouched (no redesign until the owner says so).

## 1. Board identity

| | |
|---|---|
| Amazon listing | https://www.amazon.com/dp/B0GQQDZ6DQ — "ESP32-P4-WIFI6 4.3inch Touch LCD Development Board", $44.15, sold by SMKTelec (reseller), model "ESP32-P4-WIFI6-4.3-Touch-LCD Dev Board" |
| Real maker / model | **Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3** (SKU 33874; a "-C" variant is SKU 33875) |
| Wiki | https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-4.3 (resources: `/Resources-And-Documents`) |
| Product page | https://www.waveshare.com/esp32-p4-wifi6-touch-lcd-4.3.htm |
| Demo code | https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4.3 (ESP-IDF examples 01–12, factory firmware source) |
| BSP | ESP Registry `waveshare/esp32_p4_wifi6_touch_lcd_4_3` 1.0.1 |
| Schematic | `Waveshare wiki: schematic.pdf` (PCB Rev1.2) |
| Drawing / 3D | `Waveshare wiki: mechanical/board-drawing-20260411.{pdf,dxf}`, `board-20260411.stp` (37 MB) |
| Factory images (recovery) | `Waveshare wiki: repo/firmware/`: `_20261106.bin` = chip rev3.2, `_20260820.bin` = chip rev1.3 |

## 2. Specs (sources: BSP 1.0.1 headers, Waveshare `docs/HARDWARE.md`, schematic, wiki)

| Item | This board | Dev kit + 4-DSI-TOUCH-A (current) |
|---|---|---|
| SoC | ESP32-P4NRW32, **chip rev v1.3 or v3.x (both ship)**; Waveshare default profile is rev3 | ESP32-P4 rev v1.3 (Orvo's) |
| PSRAM | 32 MB in-package (200 MHz on rev1, 250 MHz on rev3) | 32 MB |
| Flash | **32 MB** GD25Q256 NOR | 16 MB |
| Wi-Fi/BLE | ESP32-C6-MINI-1 over SDIO (ESP-Hosted 1.4.x / esp_wifi_remote 0.14.x, same lanes as Orvo) | same |
| LCD | 4.3" IPS 480×800 portrait, **ST7701**, 2-lane MIPI-DSI 500 Mbps/lane, DPI 30 MHz (~60 Hz), H 42/12/42 V 2/8/60; init table in BSP | 4" 480×800 ST7701S |
| LCD reset / backlight | GPIO27 / **GPIO26 LEDC PWM** | backlight via screen MCU at I2C 0x45 |
| Touch | **GT911** on I2C SDA GPIO7 / SCL GPIO8, addr 0x5D (or 0x14), polled; INT/RST nets exist but BSP drives neither | GT911 |
| Speaker | **ES8311** DAC → **NS4150B** amp, PA enable **GPIO53**; **GH1.25 2-pin speaker header**; **an 8 Ω 2 W 50 mm speaker is in the box** | ES8311 + NS4150B, same pins |
| Mics | **2 onboard mics on an ES7210** ADC (I2C 0x40 7-bit / 0x80 8-bit), MIC1 = left slot, MIC2 = right | 1 mic on ES8311 ADC |
| I2S | MCLK 13, BCLK 12, WS 10, DOUT 9 (→ES8311), DIN 11 (←ES7210) | same GPIOs |
| microSD | SDMMC slot 0, 4-bit: D0–D3 39–42, CMD 44, CLK 43, power via on-chip LDO ch 4 | same |
| USB-C | 2 ports on one short edge, 17.3 mm apart: **USB TO UART** (power + flash + console; `/dev/ttyACM0`/`ttyUSB0`) and **USB OTG 2.0 HS** | |
| Buttons | **POWER** (long-press 2 s = off, short = on), BOOT (GPIO35), RESET | BOOT, RESET |
| Battery | MX1.25 3.7 V Li-ion charge/discharge header; RTC battery header (rechargeable cell only) | |
| Other | MIPI-CSI 15-pin (OV5647), 40-pin 2.54 mm header (Pi-HAT-like), 4-pin pads for flashing the C6, PWR LED | |
| No Ethernet | there is no PHY on this board | IP101 |

Free GPIO on the 40-pin header: 2, 3, 4, 5, 21, 22, 28, 29, 30, 31, 32, 34, 37, 38, 46, 47, 48, 49, 50, 51, 52 (+ 24/25 if USB-FS unused, 35 = BOOT). I2C SDA7/SCL8, 5 V, 3V3 also on the header.

## 3. Mechanical (for a future housing — NOT applied to CAD)

From Waveshare's DXF + STEP (front glass face = Z 0):
- Cover glass (outline) **114.4 × 66.8 mm**, corner R2.5; active area 94.4 × 56.96 mm; bezel 10 mm left/right and 4.92 mm top/bottom (active area centred).
- Overall depth **11.15 mm** to the backs of the mounting standoffs, **12.35 mm** to the top of the 40-pin header. Glass 1.6 mm.
- PCB ≈ 60 × 102.5 mm, 1.6 mm thick, at 5.55–7.15 mm behind the glass front.
- **Mounting: 4 × M2.5 threaded standoffs** (Ø5.5 mm, 5.5 mm tall), hole pattern **92 × 50 mm**, centred on the short axis; along the long axis the pattern is offset 2.24 mm from the glass centre (holes are 13.45 mm from one short edge, 8.96 mm from the other, measured on the back view; 8.4 mm from both long edges).
- Two USB-C receptacles exit the short edge nearest the 8.96 mm holes, 17.3 mm apart, their faces ~2.25 mm inset from the glass edge.
- Existing Retro TV v2.1 (121.7 × 87.5 × 34.6 mm outside, 2.2 mm walls) has ~117 mm inside width vs 114.4 mm glass: probably fits in width but tight; the current screen window and board posts don't match. Needs a redesign.

## 4. Firmware changes (done in this branch)

| File | Change |
|---|---|
| `main/idf_component.yml` | `waveshare/esp32_p4_platform 2.0.1` → **`waveshare/esp32_p4_wifi6_touch_lcd_4_3 ==1.0.1`** (pulls esp_lcd_st7701, esp_lcd_touch_gt911, esp_codec_dev) |
| `main/board.h` (new) | board profile: all pins/addresses above |
| `main/display_p4.c/.h` | drop the 4-DSI-TOUCH-A 0x45 screen-MCU probe and headless fallback (panel is built in; GT911 probe is diagnostic only); backlight now LEDC PWM through the BSP; same 480×800 RGB565 double-buffered DPI + PPA rotation |
| `main/audio_p4.c/.h` | ES8311 now **DAC-only** (OUT device); new **ES7210 IN device** (MIC1+MIC2, slave, MCLK×256) on the same I2S port; mic read averages MIC1/MIC2 (Kconfig `ORVO_MIC_CHANNEL`: mix / MIC1 / MIC2); probes 0x18 and 0x40 |
| `main/screen_app.c` | include `bsp/esp-bsp.h` instead of `bsp/esp32_p4_platform.h`; touch code unchanged (same GT911 API) |
| `main/Kconfig.projbuild` | mic gain range 0–37 dB (ES7210 PGA), mic channel choice, Ethernet option relabelled "not on this board" |
| `sdkconfig.defaults` | 32 MB flash; rev3 default (`REV_MIN_300`, PSRAM 250 MHz); removed `BSP_LCD_TYPE_*` (BSP has one fixed panel) |
| `sdkconfig.defaults.rev1` | overlay for chip rev v1.x: `REV_MIN_100`, `SELECTS_REV_LESS_V3`, PSRAM 200 MHz (matches Waveshare `config/ci/rev1_3.defaults`) |
| `partitions.csv` | same app slot (6 MB); photos FAT grown to 0x19F0000 (fills 32 MB) |
| `main/main.c` | header comment only |

Unchanged (board-independent): `components/face_core`, `components/screen_ui`, `components/orvo_sat` (Wyoming), `components/orvo_music` (sendspin), `main/net.c` (ESP-Hosted Wi-Fi), `portal.c/html`, `photos.c` (same SD pins/LDO), `input.c` (BOOT = GPIO35), `music_app.c`, wake word, all Home Assistant/Music Assistant config. The HA side doesn't change: same Wyoming port 10700 and sendspin player; the new board will get a new IP and must be re-added (or given the old DHCP reservation).

## 5. Build results (ESP-IDF v5.5.4 on the box)

```
# rev3 (default):  idf.py -B build -D SDKCONFIG=build/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults" build
# rev1 (v1.x):     idf.py -B build-rev1 -D SDKCONFIG=build-rev1/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.rev1" build
```
Both **build OK**, orvo.bin ≈ 2.3 MB (62 % of the 6 MB slot free). Prebuilt copies (dev, untested):
- `prebuilt-rev3/` orvo-p4wifi6-v1.5.0-dev-rev3.bin, bootloader-rev3.bin, partition-table.bin
- `prebuilt-rev1/` orvo-p4wifi6-v1.5.0-dev-rev1.bin, bootloader-rev1.bin, partition-table.bin

Flash (after checking the chip revision, step 6.1). Offsets: bootloader 0x2000, partition table 0x8000, app 0x10000. Erase first: the partition table is new and the factory demo is replaced (recovery image is in `refs/repo/firmware/`).
```
python -m esptool --chip esp32p4 -p /dev/ttyACM0 erase_flash
python -m esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800 write_flash --flash_size 32MB 0x2000 bootloader-rev3.bin 0x8000 partition-table.bin 0x10000 orvo-p4wifi6-v1.5.0-dev-rev3.bin
```

## 6. Bring-up checklist when it arrives

1. Plug the **USB TO UART** port into your PC; `python -m esptool --chip esp32p4 -p /dev/ttyACM0 chip_id` → note **chip revision** (v1.3 → rev1 build; v3.x → rev3 build). Wrong profile = boot loop or DSI abort.
2. Before erasing, optionally boot the factory demo once to confirm screen/touch/speaker work out of the box.
3. Check which physical USB-C is UART vs OTG (silkscreen) and that the board powers on from USB without pressing POWER.
4. Flash, watch the console: `audio: ES8311 + ES7210 ready`, `touch ready (GT911, polled)`, Wi-Fi connects (C6 slave firmware must be ESP-Hosted 1.4.x compatible — Waveshare's own examples use the same lanes, so the factory C6 image should work; if Wi-Fi fails with an RPC/version error, reflash the C6 via the 4-pin pads).
5. Display orientation: face may be upside down for the new mounting → `FACE_ROTATE_90/270` in menuconfig; touch direction → `touch_flip` in the dashboard settings.
6. Mic: say "Hey Orvo" from 1–2 m; tune `ORVO_MIC_GAIN_DB` (ES7210, try 24→30) and try MIC1-only vs mix if wake word is weak. Confirm the ES7210 really sits on DIN GPIO11 in plain I2S (not TDM) mode — if the mic stream is silent or garbled this is the first suspect.
7. Speaker: connect the included 8 Ω 2 W speaker to the GH1.25 header; check volume and that ES8311 in DAC-only mode with `no_dac_ref` plays cleanly (Waveshare BSP uses the same mode).
8. microSD photos and the 26 MB internal photo partition.
9. Music Assistant/sendspin playback and Spotify Connect.

## 7. Open questions

- Chip revision of the unit Amazon ships (rev1.3 and rev3.2 boards both exist).
- Does the ES7210 output MIC1/MIC2 on L/R in standard I2S as assumed? Is MIC3/4 an echo reference (wiki calls the ES7210 an "echo cancellation chip")? AEC is not used yet; HA's pipeline handles barge-in by muting.
- Does the ES8311 ASDOUT also connect to GPIO11 (bus contention)? BSP runs ES8311 in DAC-only mode, which we copy, so it should be tri-stated.
- Physical order of the two USB-C ports; whether it auto-powers on USB.
- Panel colour/timing on hardware (compile only proves the code builds).
- GT911 axis/mirroring relative to the 4-DSI-TOUCH-A (may need `touch_flip` or a swap).
- "-C" variant (SKU 33875) differences — confirm the Amazon unit is the plain 33874.
