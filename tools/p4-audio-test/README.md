# p4_audio — record and play back on the ESP32-P4-Module-DEV-KIT

A first ESP-IDF program for the Waveshare **ESP32-P4-Module-DEV-KIT** (ESP32-P4NRW32X + ESP32-C6). It initializes the onboard **ES8311** codec, beeps, records about **3 seconds** from the onboard microphone at 16 kHz 16-bit, and plays the recording back through the included **8 Ω / 2 W** speaker at about **70%** volume.

After boot, press **BOOT** to run a cycle. The first cycle also starts on its own after 8 seconds if you do not press the button.

## Hardware checklist

- Plug the kit speaker into the **MX1.25 2-pin SPK** connector (silkscreen `SPK` / `J1`), not into the 5 V header.
- Use the USB-C port labeled **USB TO UART** (connector `H1`, next to the BOOT and RST buttons) for power, flashing, and the serial log. That port goes through a **CH343P** USB-UART chip.
- The other USB-C port (`H2`, labeled `USB`) can power the board but is not the UART console.

## Verified pin map

Taken from Waveshare's own schematic and official example / BSP. Use these if you change the code.

| Function | GPIO | Notes |
|---|---|---|
| I2C SDA | **7** | `ESP_I2C_SDA`, shared with touch / camera |
| I2C SCL | **8** | `ESP_I2C_SCL` |
| ES8311 I2C address | **0x18** (7-bit), **0x30** (8-bit) | CE net `Codec_CE` with 10 kΩ (R56). `ES8311_CODEC_DEFAULT_ADDR` is 0x30 |
| I2S MCLK | **13** | `I2S_MCLK` |
| I2S BCLK / SCLK | **12** | `I2S_SCLK` |
| I2S WS / LRCK | **10** | `I2S_LRCK` |
| I2S DOUT (P4 → codec) | **9** | schematic `I2S_DSDIN` (ES8311 DAC data) |
| I2S DIN (codec → P4) | **11** | schematic `I2S_ASDOUT` (ES8311 ADC data) |
| NS4150B PA enable | **53** | `PA_CTRL`, active high, R52 = 0 Ω |
| BOOT button (Key2) | **35** | active low. Also CH343 auto-download, and RMII TXD1 via R45 |
| USB-UART (CH343P) | **37 / 38** | console UART0, 115200 8N1 |

### Sources

- [Board wiki / hardware description](https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT)
- [Official schematic PDF](https://files.waveshare.com/wiki/ESP32-P4-Module-DEV-KIT/ESP32-P4-Module-DEV-KIT.pdf) — I2S, I2C, ES8311 (U8), NS4150B (U9), BOOT Key2 → GPIO35, CH343P (U1), USB TO UART (H1)
- [Waveshare `12_I2SCodec` `example_config.h`](https://github.com/waveshareteam/ESP32-P4-Platform/blob/main/examples/esp-idf/12_I2SCodec/main/example_config.h) — ESP32-P4 pins: SDA 7, SCL 8, PA 53, MCLK 13, BCLK 12, WS 10, DO 9, DI 11
- [Waveshare BSP `esp32_p4_platform.h`](https://github.com/waveshareteam/Waveshare-ESP32-components/blob/master/bsp/esp32_p4_platform/include/bsp/esp32_p4_platform.h) — same pin macros (`BSP_I2C_SDA`, `BSP_I2S_*`, `BSP_POWER_AMP_IO`)
- [Waveshare ESP-IDF guide](https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT/ESP-IDF) — examples need IDF **v5.4+**, **v5.5.4 recommended**
- [ES8311 user guide](https://files.waveshare.com/wiki/common/ES8311.user.Guide.pdf) — CE low → I2C address 0x18

This project talks to the codec with `espressif/esp_codec_dev` and the ES8311 helper, not the full `waveshare/esp32_p4_platform` BSP. The BSP's `bsp_audio_codec_speaker_init()` has passed the wrong `codec_mode` and produced silence ([issue 15](https://github.com/waveshareteam/ESP32-P4-Platform/issues/15)).

## Windows setup

Use **ESP-IDF v5.5.4** (or later 5.5.x). P4 support needs v5.3+; Waveshare's current examples want v5.5.

### 1. Install ESP-IDF

**Option A — Espressif installer (simplest)**

1. Open the official [Windows setup guide for ESP32-P4 / IDF v5.5.4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/windows-setup.html).
2. Download the installer from [https://dl.espressif.com/dl/esp-idf/](https://dl.espressif.com/dl/esp-idf/). The offline v5.5.4 package is also on the [idf-installer offline-5.5.4 release](https://github.com/espressif/idf-installer/releases/tag/offline-5.5.4).
3. Install **ESP-IDF v5.5.4**. Keep the path free of spaces and parentheses.
4. When the installer offers to install USB drivers, say yes. That covers the board's **CH343P** UART chip.
5. Finish by opening **ESP-IDF 5.5.4 PowerShell** or **ESP-IDF Command Prompt**.

**Option B — VS Code**

1. Install [Visual Studio Code](https://code.visualstudio.com/) and the official **ESP-IDF** extension.
2. In the extension setup, select **ESP-IDF v5.5.4** (or point it at the copy Option A installed). Waveshare's own [VS Code walkthrough](https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT/ESP-IDF) matches this.

### 2. Plug the board in

1. Speaker in the **SPK** connector.
2. USB cable from the laptop to **USB TO UART** (`H1`).
3. In **Device Manager → Ports (COM & LPT)** you should see something like `USB-Enhanced-SERIAL CH343 (COM5)`. Note the `COMx` number.
4. If there is no COM port, install the [WCH CH343 Windows driver](https://www.wch-ic.com/downloads/CH343SER_EXE.html) and replug the cable. Try a data-capable USB-C cable, not a charge-only one.

### 3. Build, flash, and watch the log

In the **ESP-IDF PowerShell / CMD** window (or the ESP-IDF terminal in VS Code):

```bat
cd path\to\p4-audio
idf.py set-target esp32p4
idf.py build
idf.py -p COMx flash monitor
```

Replace `COMx` with the port from Device Manager. Quit the serial monitor with `Ctrl+]`.

The CH343P has an auto-download circuit on DTR/RTS, so `idf.py flash` should reset the board for you. If it cannot connect:

1. Hold **BOOT**.
2. Tap **RST**, then release **BOOT**.
3. Run `idf.py -p COMx flash` again.

After reset you should see `Codec ready`, then a prompt to press **BOOT**. A short beep, a 3-second recording, and playback follow. Each step is logged.

## Troubleshooting

| Symptom | What to try |
|---|---|
| No COM port | Use **USB TO UART** (`H1`), a data cable, and the CH343 driver. |
| `Connecting........` never finishes | Hold BOOT, tap RST, release BOOT, then flash. Close any other serial monitor. |
| Build errors about `esp32p4` or missing headers | You are not on IDF v5.5+. Run `idf.py --version` inside the ESP-IDF shell. |
| Beep / playback silent | Speaker in **SPK**, not the 5 V header. Confirm the log got past `Codec ready` and `ES8311 acknowledged at I2C 0x18`. GPIO53 must go high to enable the amp (the firmware does this). Try a higher `PLAYBACK_VOLUME`. |
| Recording is quiet or empty | Speak close to the onboard MEMS mic (labeled `MIC`). Raise `MIC_GAIN_DB` in `main/main.c`. |
| BOOT does not start a cycle | Wait 8 seconds for the first automatic cycle. GPIO35 is also Ethernet TXD1; this app does not start Ethernet, so the button should still work after boot. |
| Flash succeeds but the chip looks like the wrong revision | Some early P4 modules need a chip-revision override. See Waveshare's [chip revision notes](https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT/ESP-IDF) in the Platform repo docs. |

## Project layout

```
p4-audio/
  CMakeLists.txt
  sdkconfig.defaults
  README.md
  main/
    CMakeLists.txt
    idf_component.yml
    main.c
```

Unconfirmed / worth knowing: the exact CE pull of R56 is written as a 10 kΩ on `Codec_CE` in the schematic; Waveshare's BSP and every official example treat the address as 0x18, which matches CE pulled low. BOOT is confirmed as GPIO35 on the schematic, but that pad is shared with Ethernet TXD1, so do not also initialize the PHY if you want to keep using BOOT as a user button.
