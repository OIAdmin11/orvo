# Orvo housing v3: Retro TV (no antenna) for the Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3

A new version of the v2.1 Retro TV, rebuilt around the all-in-one board (SKU 33874: 4.3" 480x800 touch screen, P4 + C6, ES8311/ES7210 audio, dual mics).
It keeps the v2 look: a white rounded box, a bronze screen bezel, a knurled bronze dial on the side, and two bronze cone feet. The v2 designs are in `../../archive/housings-v2/`.

**Outside size:** body 131.8 W x 76.2 H x 26.3 D mm. Overall it is 136.8 x 92.0 x 27.9, including the feet, dial, bezel and POWER pin.
Compared with v2.1 (116.7 x 73.5 x 33.0), it is 15 mm wider and 6.7 mm thinner.

## How the board sits
All numbers come from Waveshare's STEP (`board-20260411.stp`, 1220 solids, from the Waveshare wiki; not redistributed here), imported by `load_board.py`. Download it and put it next to `load_board.py` as `board.stp`, or point `ORVO_BOARD_STEP` at it.
- **Orientation:** USB-C ports exit the **right side** (seen from the front). The 40-pin header is at the bottom, and RESET/BOOT/POWER are on the top edge.
  - Firmware: set the display and touch rotation for this landscape orientation once the board arrives.
- **Glass and window:**
  - The glass (114.4 x 66.8, R2.5) sits in the front shell pocket (0.2 mm clearance per side) behind a 2 mm front lip, with a 0.3 mm gap.
  - The glass is located by the posts, so it is never squeezed. Its overhanging border is only 0.55 mm thick.
  - The window is the visible area plus 0.5 mm per side (95.4 x 57.96). The bronze bezel's inner edge has a 1 mm chamfer, so touch reaches the whole visible area.
- **Board mounting:** 4 back-shell posts land exactly on the board's 4 M2.5 through-threaded standoffs.
  - Standoffs: 92.0 x 50.0 mm apart, offset 2.24 mm toward the USB end, with their backs 11.15 mm behind the glass.
  - Each post tip is Ø5.4 on a Ø7 boss. The screws are **M2.5 x 14** from the back, with 3.5 mm of thread engagement. The screw tip stops 3.6 mm short of the LCD module.
- **Shell joint:** the front shell is a solid frame. 4 x **M2.5 x 20** screws (X ±60, Z ±25) go from the back through posts into Ø2.2 pilot holes in the frame, giving 4.25 mm of thread engagement.
  - Tongue-and-rabbet joint as in v2.
- **USB-C opening:** one 30.2 x 8 mm opening in the right wall clears **both** ports.
  - Ports: upper = USB TO UART (Z +8.6, power, flashing, `/dev/ttyACM0`); lower = USB OTG (Z −8.6).
  - Clearance is 0.5 mm per side around a 12 x 7 plug overmold. The receptacle face is 10.95 mm inside the outer wall. A right-angle cable can turn toward the back.
- **Mics:** 2 sealed tubes (OD 4.4, bore 1.8) run from the back wall to 0.4 mm above MIC1 (X 42.3, Z +27.5) and MIC2 (X 42.3, Z −27.3).
- **Speaker:**
  - **Pocket:** a 34.4 mm square pocket on the inside of the back wall (4 corner rims, 4 mm tall), centred at X 6, Z 0. It accepts any speaker up to 34 x 34 x 6.8, including the 30 x 20 x 6.8 "Speaker (B)" from v2.
  - **Grille:** 6 horizontal slots in the back wall in front of it.
  - **Lead path:** the rim is open in the middle of every side, so the lead can leave toward the SPK header (X 28.4–34.1, Z 24.1–28.9). The plug enters the header from below, toward the board centre.
  - **Slack:** the routed lead path is about 30 mm, so the reported 50 mm lead leaves about 20 mm of slack. A 3 x 3 mm lead keep-out stays 1.2 mm or more clear of every board part.
- **Buttons:** pin holes through the top wall, each with a 45° supported guide ending 1 mm above the switch nub (Z 30.4).
  - From the front, left to right: **POWER** (X −26.0, Ø2.2, with the bronze push-pin), **BOOT** (X −17.7, Ø1.8), **RESET** (X −9.3, Ø1.8). Use a paperclip for BOOT and RESET.
- **Ventilation:** 8 slots in the back over the C6/P4 side, 11 slots in the top, and 17 slots in the bottom between the feet.
- **Feet** at X ±50. The **dial** moved to the **left** side because the USB-C ports now use the right side.

## Fit check (real STEP in the assembly)
Full results are in `FIT_CHECK_v3.md` and `fit_check_v3.json`. Each part was checked with an exact OCCT boolean intersection against every board solid within 2.5 mm.

| check | result |
|---|---|
| Front shell / back shell / bezel / dial / feet / POWER pin vs board | **0.0 mm³ overlap** (total) |
| Closest board parts to the back shell | Standoff backs 0.0 (intended seat, face contact). Mics 0.4. Switches 1.0 |
| Front shell vs glass / LCD module | 0.2 / 1.95 mm |
| Bezel vs glass | 1.1 mm |
| Post axes vs STEP standoff centres | 0.004–0.012 mm. Pattern 92.004 x 50.008, offset 2.244 |
| Screw path through standoffs + PCB | clear (0.000 mm³ in a Ø2 probe) |
| Mic tube axes vs mic centres | 0.003 / 0.004 mm |
| Button holes vs switch nubs | 0.002 mm |
| USB-C opening vs receptacles | 1.92 mm above and below the shell, 1.71 mm at the ends. 12 x 7 plug has 0.46–0.5 mm clearance to both shells |
| Speaker (30x30x5 assumed, 34x34x6.8 max, 30x20x6.8 alt) vs board | > 3 mm clear. 0 overlap with the shells (sits on the back wall) |
| Speaker plug / lead keep-out vs board | 0 overlap (plug touches the header as intended; lead 1.17 mm) |
| Shell vs shell | 0 overlap |

## Print settings (PLA, 0.4 nozzle, tested on a Bambu P1S 256³ bed)
- 0.2 mm layers, 4 walls, 20% gyroid infill, **no supports** on any part.
- Part orientation:
  - Front shell: front face down. Use a smooth PEI plate for a glossy front.
  - Back shell: back face down. The button guides have 45° undersides, and the slot ends are rounded.
  - Bezel: front face down, flange up.
  - Dial: knurled face down, peg up.
  - Feet: wide end down.
  - POWER pin: head down, at 0.12 mm layers. Print 2–3 and keep the straightest.
- Plates: `tv3_white_plate1.3mf` (two shells) and `tv3_bronze_plate1.3mf` (accents). There is one 3MF per part in `3mf/` and one STL per part in `stl/`, already in print orientation.
- Fits use 0.2 mm clearance per side. If your printer over-extrudes, print the front shell first and test-fit the glass.

## Hardware
| qty | part | use |
|---|---|---|
| 4 | M2.5 x 14 pan/cap screw (head ≤ Ø5.0) | back shell → board standoffs. x12 also works (2.5 mm thread). Do not go above x16 |
| 4 | M2.5 x 20 pan/cap screw | back shell → front-shell pilot holes (self-threads into PLA). For heat-set inserts, drill the pilots to the insert's size |
| 1 | speaker that comes with the board (8 Ω 2 W, GH1.25) | back-wall pocket |
| – | double-sided foam tape, 0.5–1 mm | speaker face to the back wall, as a ring around the grille (holds it and seals it) |
| – | optional: 0.3–0.5 mm felt or foam strip | behind the front lip (stops dust and rattle) |
| 1 | right-angle USB-C cable (head ≤ 12 x 7 mm, neck ≥ 11 mm) | power and flashing on the upper port |
| – | CA glue | bezel flange, dial peg, feet pegs |

## Assembly
1. Glue the bezel into the front window (the flange locates it). Glue the dial peg into the left side and the feet pegs into the bottom.
2. Pre-thread the 4 front-shell pilots by driving an M2.5 x 20 in and out once.
3. Put a foam-tape ring on the speaker's sound face. Press it into the back-wall pocket facing the grille, with the lead leaving on the side toward the USB-C end and top. Then plug it into the **SPK** header: the plug goes in from below and clicks.
4. Lay the board glass-down into the front shell pocket, USB-C toward the right-hand opening.
5. Lower the back shell onto it: tongue into the rabbet, posts onto the 4 standoffs. Keep the speaker lead out of the rim.
6. Fit the 4 x M2.5 x 14 board screws (snug only), then the 4 x M2.5 x 20 shell screws.
7. Drop the bronze POWER pin into the left-most top hole. It rests on the switch, and pressing the head presses POWER.
8. Plug a right-angle USB-C into the **upper** port (USB TO UART) for power and flashing. The lower port is USB OTG.

## Files
- `build_tv_v3.py`: the parametric build. It imports `../lib/orvo_common.py`, a copy of the v2 library.
- `load_board.py`: places the STEP.
- `fit_check_v3.py`, `render_v3.py`, `make_assembly_v3.py`: fit check, renders, and assembly export. `run_all.sh` rebuilds everything in about 5 minutes.
- `step/`: one STEP per part, plus `tv3_assembly_housing.step` (housing, screws, speaker) and `tv3_assembly_with_board.step` (the same plus the full Waveshare board STEP).
- `renders/`:
  - `tv3_assembled_34.png`, `tv3_back_34.png`, `tv3_assembled_front.png`, `tv3_exploded.png`
  - `tv3_inside_real_board.png`
  - Sections: `tv3_section_X+48_posts.png`, `tv3_section_Z+25_posts.png`, `tv3_section_Z+8.6_usb_uart.png`, `tv3_section_X+42.3_mics.png`, `tv3_section_X-26_power.png`, `tv3_section_X+30_spk_lead.png`
  - `tv3_FIT_overview.png`: a 6-panel summary.

## Check when the board arrives (Nov 18)
1. **Speaker:** Waveshare publishes no drawing for it. From photos it is a square cavity speaker, about 25–32 mm wide and about 5 mm thick, with a short lead.
   - Measure the size and thickness.
   - Check where the lead exits and which face is the sound face.
   - Measure the lead length (listed as "50mm").
   - If it is larger than 34 x 34 x 6.8, change `SPK_MAX` and rerun `run_all.sh`.
2. **USB-C ports:** confirm from the silkscreen that the upper port (header at the bottom) is USB TO UART. The opening clears both ports either way.
   - Check that your right-angle cable head is ≤ 12 x 7 mm.
3. **Power-on:** does the board power on from USB by itself, or does it need a POWER press? The push-pin is there for the second case.
4. **Mics:** check that they are top-ported (a hole in the top of the can). The STEP has no port detail, so the tubes assume a centred port.
5. **Standoffs:** check they take M2.5 (the STEP shows a through bore with 2.2 mm minor diameter).
6. **Rotation:** set the display and touch rotation for "USB-C on the right, header down".
7. **TF card:** the TF card slot can't be reached with the housing closed. Remove the back to swap the card.
8. **Glass edge:** the overhanging glass border is only 0.55 mm thick. Don't lever on it when you seat the board.
