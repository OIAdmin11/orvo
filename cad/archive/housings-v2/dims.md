# Orvo housings v2 - hardware dimensions used

Every number below is a constant in `lib/orvo_common.py` (shared by all four concepts).
Units mm. Coordinates: X = robot's right, Y = depth backwards (display front glass at Y = 0), Z = up.
Status key: **V** = read from a manufacturer drawing/spec, **D** = scaled/derived from a drawing (±0.5 mm), **A** = assumption/estimate - measure before final print.

## 1. Display - Waveshare 4-DSI-TOUCH-A (4" 720x720 MIPI-DSI, capacitive touch)
Source: https://docs.waveshare.com/4-DSI-TOUCH-A (outline drawing saved as `refs/4-DSI-TOUCH-A-Dimensions.png` / `.webp`)

| item | value | status |
|---|---|---|
| outline W x H | 108.30 x 65.10 | V |
| thickness at edge (glass + frame) | 5.80 | V |
| outline corner radius | 3.0 | A (estimated from drawing) |
| active area | 86.40 x 51.84, centred | V |
| window cut in the front shell | active area + 0.6 per side = 87.6 x 53.04, R1.5 | design choice |
| metal backplate on the rear | 59.0 x 40.0 x 2.1, centred at X = -5.8 (reaches Y = 7.9) | D |
| corner mounting holes | 100.0 x 56.0 pattern, M2.5 threaded standoffs, OD 4.5, protrude 3.0 | V pattern / D standoff OD+length |
| Pi-pattern standoffs (carry the P4 board) | X = +39.0 / -19.0 (58 apart), Z = +/-24.5 (49 apart), OD 5.0, protrude 5.0 | D; vertical centring **A** |
| FPC adapter board on rear | X 24.15..38.65, 40 tall, 3.0 thick | D |
| FPC fold keep-out (around the board's USB-C edge) | X -16..0, Y 6.0..15.4, Z -31.8..-28.3 | A |

## 2. Main board - Waveshare ESP32-P4-Module-DEV-KIT (ESP32-P4 + ESP32-C6)
> **v2.1 (TV fix, Nov 16 2026):** the board numbers in `lib/orvo_common.py` were re-measured from Waveshare's official STEP, DXF and PDF package (`refs/p4-mech/`, ESP32-P4-Module-DEV-KIT-20250427.zip). The table below is the v2.0 record. Corrections: USB-C centres at bx 11.215 (USB TO UART) and 27.015 (USB), centre 1.17 above the PCB top, face 1.08 past the edge. USB-A ports are stacked doubles, 16.2 tall. The SPK connector is a Molex 1.25 2-pin at bx 64.4-68.5 / bz 7.8-15.5. Mic is at bx 67.26 / bz 2.8. BOOT / RST are at bz 36.4 / 42.6. Holes confirmed: 4 x dia 3.0 at 3.5 from the edges, 58 x 49. See `tv/FIX_NOTES_v2.1.md`.
Source: https://www.waveshare.com/wiki/ESP32-P4-Module-DEV-KIT (size drawing saved as `refs/ESP32-P4-Module-DEV-KIT-details-size.jpg`, also `refs/ESP32-P4-Module-DEV-KIT.pdf`, `refs/...-details-intro.jpg`, `refs/...-details-inter.jpg`)

| item | value | status |
|---|---|---|
| PCB | 85.0 x 56.0 x 1.6 | V |
| mounting | 4 holes on the Pi-style 58 x 49 pattern -> sits directly on the display's Pi standoffs (PCB underside at Y = 10.8, top at Y = 12.4) | D |
| RJ45 | bx 66.5-90.2, bz 37.8-53.8, 13.5 tall (overhangs the PCB edge ~5 mm) | D outline / **A** height |
| USB-A x2 (stacked side by side) | bx 70.6-90.5, bz 2.4-15.5 and 20.4-33.5, 7.0 tall | D / A height |
| 40-pin header | bx 6.0-64.0, bz 0.5-5.6, 8.5 tall | D / A height |
| P4 module (shield can) | bx 15.0-42.8, bz 11.0-38.0, 3.5 tall | D / A height |
| display FPC connector | bx 45.0-56.7, bz 33.0-54.0, 2.6 tall | D / A |
| USB-C "UART" (bx 10.1) and USB-C "USB" (bx 27.3), both on the bz = 56 edge | 9.0 wide, 3.3 tall | D |
| BOOT / RST buttons on the bx = 0 edge | bz 37.2 / 42.1 | D |
| C6 UART / 5V header | bx 1.5-7.5, bz 13-27, 4.3 tall | D / A |
| speaker connector | bx 64-70, bz 8-12.5, 4.0 tall (centre bx 66.9, bz 10.3) | D; connector type **A** (not confirmed against the speaker's PH1.25 plug) |
| onboard MEMS mic | bx 67.0, bz 2.1, 3.5 x 2.7 x 1.1 (acoustic tube to the shell) | D position / A size |
| board -> robot mapping | X = 42.5 - bx, Z = 28 - bz (+ concept DZ) | - |

## 3. Speaker - **ASSUMED** Waveshare "8 ohm 2W Speaker (B)", SKU 27859 (2030 cavity speaker)
Source: https://www.waveshare.com/product/8ohm-2w-speaker-b.htm  - "size 20 x 30 x 6.8 mm", "2PIN PH1.25 connector, approx. 120 mm cable".

| item | value | status |
|---|---|---|
| body | 30.0 x 20.0 x 6.8 | V (for this SKU) |
| lead | ~120 mm, PH1.25 2-pin | V (for this SKU) |

**Assumption flag:** The actual speaker was never confirmed. All four housings are built around this 30 x 20 x 6.8 box with 0.2 mm clearance. A different speaker (e.g. a round 28/40 mm driver or the 8 ohm 2W "(A)" variant) needs the cradle re-cut. Also confirm the PH1.25 plug matches the board's speaker header (adapter lead may be needed). In the astronaut the lead route (board header -> helmet floor -> collar -> torso) is ~95 mm, leaving ~25 mm slack with the 120 mm lead.

## 4. Cable / plug keep-out (assumption)
| item | value | status |
|---|---|---|
| USB-C plug | 90-degree ("up/down angle") plug: 13.0 W x 8.0 T x 20.0 below the board edge | **A** - a straight plug does NOT fit any concept |

## 5. Print / fit parameters (design choices, all concepts)
| item | value |
|---|---|
| wall | 2.2 (PLA) |
| fit clearance | 0.2 per side |
| front wall ahead of the glass | 2.0 |
| front/back shell joint | split plane Y = 6.5, 1.6 mm rabbet (front keeps outer 1.0 mm, back tongue 1.2-2.2 inset) |
| accent pegs/pins | 3.0 dia printed pins, 7.6 long, in 3.4 sockets (glue optional) |
| clamp screws | M2.5 through the back shell into the display's corner threads, 3 mm engagement, 2.8 clearance hole, 5.4 counterbore; length picked per post (20 or 25) |
| printer | Bambu Lab P1S, 256 x 256 x 256 bed |
