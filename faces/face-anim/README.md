# face_anim: animated robot face for the ESP32-P4

This firmware runs Orvo's six robot faces on a **Waveshare ESP32-P4-Module-DEV-KIT** with a **Waveshare 4-DSI-TOUCH-A** screen (4", 480×800 portrait, ST7701S, 2-lane MIPI-DSI). The face is drawn in landscape at **800×480** and rotated onto the portrait panel in hardware.

* The six expressions are **happy, fierce, sleepy, talking, drinking** (the READY BULL can) and **thinking** (chin tap). Each one has an intro, an idle loop and an outro.
* A random scheduler switches expressions every **4–15 s**. It never shows the same one twice in a row, and the times are configurable.
* To move to the next expression in order, press **`q`** in the serial console or press the **BOOT** button. This also restarts the random timer, and every change is logged.
* Desktop previews are made by the **same C code** that runs on the board (see `previews/`).

> **Status:** this builds cleanly for `esp32p4` with ESP-IDF **v5.5.4** on Ubuntu, but it **has not run on real hardware yet**. See "Not yet verified on hardware" below.

---

## 1. Hardware hookup

Waveshare's own guide for this pairing is [4-DSI-TOUCH-A → Working with ESP32-P4](https://docs.waveshare.com/4-DSI-TOUCH-A/User-Guide-ESP32-P4). It uses the ESP32-P4-Module-DEV-KIT as its example.

1. **Ribbon (FPC):** the screen's 22-pin end goes into the display, and the 15-pin end goes into the board's **DISPLAY** (MIPI-DSI) connector. Waveshare's photo shows the contacts facing the arrows on both ends. Use the screen's matching cable: Waveshare's "MIPI-DSI-Cable" 15→22 pin.
2. **5 V power lead:** run a red/black lead from the board's **5V / GND** header pins to the screen's power connector. The screen needs 4.75–5.25 V and **at least 180 mA** ([4-DSI-TOUCH-A electrical specs](https://docs.waveshare.com/4-DSI-TOUCH-A)).
3. **USB-C** into the board's **USB TO UART** port (CH343). That port powers the board and carries the console at 115200 baud.

The **backlight** is not a GPIO. A controller on the screen at **I2C address 0x45, register 0x96** handles it, reached over the board's I2C bus (SDA GPIO7, SCL GPIO8, on the FPC). The BSP call `bsp_display_brightness_set()` writes it. Sources: Waveshare's guide above and the BSP's `esp32_p4_platform.c`.

## 2. Controls

| Input | Action |
|---|---|
| `q` (console) or **BOOT** button | Next expression in order (happy → fierce → sleepy → talking → drinking → thinking → …). Also restarts the random timer. |
| `1` … `6` | Jump to an expression: 1 happy, 2 fierce, 3 sleepy, 4 talking, 5 drinking, 6 thinking |
| `p` | Pause or resume the random scheduler |
| `r` | Switch to a random expression now |
| `h` / `?` | Print help |

Every change is logged like this:

```
I (12345) face: expression -> drinking (random)
I (15012) face: expression -> thinking (console 'q')
I (18020) face: expression -> happy (BOOT button)
I (20000) face: 30.0 fps loop, 30.0 flips/s, render 6.1 ms, rotate+flip 4.0 ms, worst frame 18.2 ms [happy]
```

Keys go to the board through `idf.py monitor`; just type in the monitor window. BOOT is GPIO35, active low, polled every 10 ms and debounced over 30 ms.

## 3. Build and flash: Ubuntu

```bash
# one-time: ESP-IDF v5.5.4
sudo apt install git wget flex bison gperf python3 python3-venv cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32p4
sudo usermod -aG dialout $USER     # then log out and back in (serial port access)

# every shell
. ~/esp/esp-idf/export.sh

cd face-anim
idf.py set-target esp32p4          # first time only (sdkconfig.defaults is applied here)
idf.py build                       # downloads waveshare/esp32_p4_platform 2.0.1 + deps on first build
idf.py -p /dev/ttyACM0 flash monitor   # the CH343 may show up as /dev/ttyACM0 or /dev/ttyUSB0
```

Quit the monitor with `Ctrl+]`.

## 4. Build and flash: Windows (ESP-IDF 5.5.4)

1. Install ESP-IDF **v5.5.4** with Espressif's Windows installer from [dl.espressif.com/dl/esp-idf](https://dl.espressif.com/dl/esp-idf/) (or the [offline-5.5.4 release](https://github.com/espressif/idf-installer/releases/tag/offline-5.5.4)), following the [v5.5.4 Windows guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/windows-setup.html). Keep the install path free of spaces, and let it install the USB drivers.
2. Plug into **USB TO UART** and note the port under **Device Manager → Ports**, for example `USB-Enhanced-SERIAL CH343 (COM5)`. If no port appears, install the [WCH CH343 driver](https://www.wch-ic.com/downloads/CH343SER_EXE.html) and check that your cable carries data.
3. Unzip `face-anim.zip` to a short path such as `C:\robot\face-anim`.
4. Open the **ESP-IDF 5.5.4 PowerShell** (or CMD) shortcut and run:

```bat
cd C:\robot\face-anim
idf.py set-target esp32p4
idf.py build
idf.py -p COM5 flash monitor
```

If flashing can't connect: hold **BOOT**, tap **RST**, release **BOOT**, then run the flash command again. The VS Code ESP-IDF extension also works; select IDF v5.5.4 in its setup.

> If you switch machines or change `sdkconfig.defaults`, delete `sdkconfig` and `build/` first, so the defaults (panel select, PSRAM, chip revision) are applied again.

## 5. menuconfig options

Run `idf.py menuconfig` and open **Robot Face**:

| Option | Default | Meaning |
|---|---|---|
| `FACE_DWELL_MIN_MS` / `FACE_DWELL_MAX_MS` | 4000 / 15000 | Random time on each expression |
| `FACE_TARGET_FPS` | 30 | Frame loop rate (only flips the screen when something changed) |
| `FACE_START_EXPRESSION` | 0 (happy) | Boot face; 6 = random |
| `FACE_AUTO_START` | y | Start the random scheduler at boot (otherwise only `q`/BOOT/keys change it) |
| `FACE_ROTATION` | 90° | Use **270°** if the face is upside down in your mount |
| `FACE_BOOT_GPIO` | 35 | BOOT key (Key2) per the Waveshare schematic |
| `FACE_BACKLIGHT_PERCENT` | 100 | Screen brightness through I2C 0x45 |
| `FACE_LOG_FPS` | y | Log fps and render timings every 5 s |

These are already set in `sdkconfig.defaults` (under **Board Support Package (ESP32-P4)** in menuconfig): `BSP_LCD_TYPE_480_800_4_INCH_A` (the 4-DSI-TOUCH-A), RGB565, and `BSP_LCD_DPI_BUFFER_NUMS=2` (two frame buffers, no tearing).

## 6. How it works

* **`components/face_core/`** is plain C99 with no ESP-IDF dependencies.
  * `face_anim.c`: each expression is a small procedural builder. It emits about 5–15 vector primitives per frame (filled ellipses with an optional angled cut for the fierce eyes, round-capped strokes, filled polygons, and the can sprite). The geometry is taken from the final face generator, so idle poses match the approved PNGs.
  * **Transitions:** every expression collapses into the same neutral pose (two short bars and a flat mouth) in 0.16 s, then the next one opens out of it. This works like a blink-cut combined with a shape morph. Oval eyes share a random blink every 2.2–5.5 s, with an occasional double blink.
  * `face_render.c`: an antialiased RGB565 rasterizer. It compares each frame's primitives with the previous frame's and **redraws only the changed rectangles**. `tools/preview/face_preview verify` checks this pixel-for-pixel against a full redraw.
  * The **READY BULL** can is our own parody design. It is baked once from the Python art (`tools/make_can_sprite.py` → `can_sprite.c`, 188×419 RGB565+A8, about 236 KB of flash). At boot it is pre-rotated at 2° steps into about 5.5 MB of PSRAM, so even the tilt-in is a plain alpha blit.
  * `face_sched.c`: the random dwell scheduler, with no immediate repeats, plus the manual next/jump controls.
* **`main/`** holds the device code.
  * `display_p4.c` uses Waveshare's BSP (`bsp_display_new`). The BSP powers the MIPI D-PHY from on-chip LDO channel 3 at 2.5 V, creates the 2-lane DSI bus at 500 Mbps, and runs the ST7701S init sequence for the 4-DSI-TOUCH-A.
  * Each changed frame is rotated 90° by the ESP32-P4 **PPA** (pixel processing accelerator) into the hidden DPI frame buffer and flipped at vsync. If the PPA fails, a CPU rotation takes over.
  * `input.c` handles the UART0 console keys and the BOOT button. `main.c` runs the loop, pinned to core 1 at 30 fps.

### Why not LVGL widgets or pre-rendered frames?

Pre-rendered 800×480 frames for six looping animations would need hundreds of MB, or a heavy decoder. LVGL widgets could not easily do the eye/mouth morphs or the angled-cut ovals. A small custom rasterizer keeps the art crisp at any pose, makes transitions free, uses under 1 MB of app flash, and runs unchanged on a PC for previews. The BSP still pulls in LVGL 9 as a dependency, but it is never started. It is there if you want touch or UI widgets later.

### Talking + audio (hook for later)

`face_anim_set_talk_level(&anim, level)` with `level` in 0..1 drives the mouth directly. Feed it the speaker or mic RMS from the `p4-audio` project. Pass `-1` to go back to the built-in random babble, which already has syllables, words and pauses.

## 7. Prebuilt firmware (skip the build)

`prebuilt/` holds the binaries from the Ubuntu build, so you can try the board before installing the toolchain. From any shell with Python (`pip install esptool`):

```bash
cd prebuilt
python -m esptool --chip esp32p4 -p COM5 -b 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_size 16MB --flash_freq 80m 0x2000 bootloader.bin 0x8000 partition-table.bin 0x10000 face_anim.bin
```

Then open any serial terminal at 115200 (for example `python -m serial.tools.miniterm COM5 115200`) and press `q`. These binaries use the defaults: rev v3.0+ chip, 90° rotation, 4–15 s dwell.

## 8. Desktop previews

```bash
tools/make_previews.sh        # needs gcc + ffmpeg; writes previews/*.gif and demo-all-six.mp4/.gif
tools/preview/face_preview verify 120   # dirty-rect == full redraw check + timing
```

`previews/` contains `happy.gif`, `fierce.gif`, `sleepy.gif`, `talking.gif`, `drinking.gif`, `thinking.gif` (800×480, 25 fps, each loop runs intro → idle → outro), plus `demo-all-six.mp4` (800×480, 30 fps) and `demo-all-six.gif` (480 px). The demos step through all six as if `q` were pressed every 5.5 s.

## 9. Adding a new expression

1. In `components/face_core/include/face_core.h`, add `EXPR_WINK` (for example) **before** `EXPR_COUNT`.
2. In `face_anim.c`:
   * Add the name to `k_names[]`.
   * Write `static void build_wink(const face_anim_t *a, face_scene_t *s, float t, float o)`. `t` is seconds since its intro started. `o` is the open amount: it goes from 0 to 1 during the intro (it can overshoot) and from 1 back to 0 during the outro.
   * Use the helpers `oval_eye()`, `smile()`, `mouth_curve()`, `open_d_mouth()`, `ellipse()`, `cubic_stroke()`, `capsule()`, `polygon()` and `sparkle()`. Lerp from the neutral pose with `o` so transitions stay smooth.
   * Add the case in `face_anim_build()`, and optionally in `intro_open()` and `face_anim_update()` if it needs random events.
3. Put variable-count parts (particles and so on) **last** in the scene, which keeps dirty rectangles small.
4. Check it on the desktop: `tools/preview/build.sh && tools/preview/face_preview clip wink 6 | ffplay -f rawvideo -pixel_format rgb24 -video_size 800x480 -framerate 30 -`
5. The `1..6` jump keys in `input.c` cover the first six. Extend the range if you want a key for the new face.

## 10. File map

```
face-anim/
  CMakeLists.txt, partitions.csv (6 MB app), sdkconfig.defaults, dependencies.lock
  main/
    main.c            loop, scheduler, logging, memory setup
    display_p4.c/.h   BSP display bring-up, PPA rotate, double-buffer flip
    input.c/.h        console keys (UART0) + BOOT GPIO35
    Kconfig.projbuild "Robot Face" menuconfig options
    idf_component.yml waveshare/esp32_p4_platform 2.0.1
  components/face_core/
    include/face_core.h   public API
    face_anim.c           the six animations + transitions + blinks
    face_render.c         AA rasterizer + dirty rects + can cache
    face_sched.c          random/manual scheduler
    can_sprite.c/.h       GENERATED READY BULL sprite
  tools/
    make_can_sprite.py    regenerates can_sprite.c from faces_src/
    faces_src/            copy of the final face generator (canvas.py, generate_v3.py)
    preview/              desktop preview tool (same C code) + build.sh
    make_previews.sh      renders previews/
  previews/               GIF/MP4 previews
  prebuilt/               bootloader.bin, partition-table.bin, face_anim.bin (default config)
```

## 11. Sources for the hardware details

* Waveshare, [4-DSI-TOUCH-A: Working with ESP32-P4](https://docs.waveshare.com/4-DSI-TOUCH-A/User-Guide-ESP32-P4): "ESP32-P4-Module-DEV-KIT drives this screen via MIPI 2-lane", use the `waveshare/esp32_p4_platform` BSP, and the backlight is "register 0x96 of device 0x45".
* Waveshare, [4-DSI-TOUCH-A overview](https://docs.waveshare.com/4-DSI-TOUCH-A): input 4.75–5.25 V, input current ≥ 180 mA.
* BSP [`waveshare/esp32_p4_platform` 2.0.1](https://components.espressif.com/components/waveshare/esp32_p4_platform):
  * `Kconfig`: `BSP_LCD_TYPE_480_800_4_INCH_A` = "Waveshare 4-DSI-TOUCH-A Display".
  * `include/bsp/display.h`: 480×800, `BSP_LCD_MIPI_DSI_LANE_NUM 2`, 500 Mbps per lane, `BSP_MIPI_DSI_PHY_PWR_LDO_CHAN 3` ("LDO_VO3 is connected to VDD_MIPI_DPHY") at 2500 mV.
  * `include/bsp/esp32_p4_platform.h`: `BSP_LCD_BACKLIGHT`, `BSP_LCD_RST` and touch reset/INT are all `GPIO_NUM_NC`; I2C is SDA 7 / SCL 8.
  * `esp32_p4_platform.c`: the ST7701S init table for the 4-inch A panel, 30 MHz DPI clock, and the I2C 0x45/0x96 brightness write.
* Waveshare [ESP32-P4-Platform](https://github.com/waveshareteam/ESP32-P4-Platform) examples `13_Displaycolorbar` / `14_lvgl_demo_v9`: the same BSP version and `sdkconfig.defaults` base, with the ESP32-P4-Module-DEV-KIT marked supported. `docs/ESP32P4_REVISION_CONFIG.md` covers the chip-revision profiles.
* BOOT = GPIO35 (Key2), per the [board schematic](https://files.waveshare.com/wiki/ESP32-P4-Module-DEV-KIT/ESP32-P4-Module-DEV-KIT.pdf), as used in the earlier `p4-audio` project.

## 12. Not yet verified on hardware, and how to fix each

| Item | Status / fix |
|---|---|
| Panel bring-up | Uses Waveshare's own BSP path for this exact panel. Compile-verified only. If you get a black screen with a good log, check the FPC orientation and the 5 V lead. Waveshare's `13_Displaycolorbar` example is a good isolated test. |
| Which way is "up" | The 90° vs 270° rotation depends on how the screen is mounted. Flip `FACE_ROTATION` if the face is upside down. |
| Colors | RGB565 in RGB order, as the BSP sets. If red and blue look swapped (blue READY BULL banner), report it; the fix is the PPA `rgb_swap` flag in `display_p4.c`. |
| Frame rate on the P4 | Desktop (x86) timing: incremental frame average 0.2 ms, worst 3.5 ms (the READY BULL can sliding in, about 200k px redrawn). The P4 HP core (360–400 MHz, PSRAM frame buffer) is probably 15–30× slower. Expect a ~5 ms average, comfortably 30 fps, with a possible short dip to ~15 fps during the 0.6 s can slide-in. PPA rotation of a full frame should take a few ms. Check the 5-second fps log line and lower `FACE_TARGET_FPS` if needed. |
| Boot time | Pre-rotating the can takes about 37 ms on a PC, likely about 1 s on the P4 at boot (logged). |
| Chip revision | `sdkconfig.defaults` targets ESP32-P4 **rev v3.0+** (Waveshare's default profile). If flashing reports a revision mismatch on an older v1.x module, set `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` and `CONFIG_ESP32P4_REV_MIN_100=y`, then delete `sdkconfig` and rebuild. |
| BOOT button | GPIO35 is also the Ethernet RMII TXD1 pin on this board. It works because this app does not start Ethernet; if you add Ethernet later, move "next" to another input. |
| Console keys | Read through the UART0 driver (`uart_vfs_dev_use_driver`). This was not tested live, though it is the standard IDF pattern. |
