# Orvo housings v2 - printable bodies for the Bambu Lab P1S

Four concepts, all built around the same real hardware (see `dims.md`):
Waveshare 4-DSI-TOUCH-A 4" display + ESP32-P4-Module-DEV-KIT (bolted to the display's Pi standoffs) + 30x20x6.8 cavity speaker (assumed).
White = body (PLA white), bronze = accents (PLA bronze/silk copper). Everything fits the 256 mm bed; each concept has one white and one bronze plate.

Rebuild any concept: `cd <concept> && python3 build_<concept>.py` (writes `step/`, `stl/`, `renders/`, `*_plate1.3mf`, `FIT_REPORT.md`, `fit_report.json`).
Parametric code shared in `lib/orvo_common.py`.

## Common to every concept
- **Display + board stack:** display glass sits in the front-shell pocket (window = active area + 0.6 mm). The P4 board screws onto the display's 4 Pi standoffs with the 4 short M2.5 screws that come with the display kit (not counted below). The back shell clamps the stack with 4 x M2.5 screws through its posts into the display's corner threads (3 mm engagement). **No heat-set inserts are needed in any concept.**
- **USB-C:** needs a 90-degree (up/down angle) USB-C cable - a straight plug won't fit.
- **Mic:** acoustic tube from the onboard mic to a 1.8 mm hole in the back shell. **BOOT/RST:** 1.6 mm paperclip holes (all but owl).
- **Pins:** 3 x 7.6 mm printed bronze pins in 3.4 mm sockets; push-fit, add a drop of CA where noted. The TV has no separate pins — its dial and feet use integral pegs.
- **Slicer:** 0.2 mm layers, 3 walls, 15% gyroid; white shells with "tree supports, build plate + model" only where listed below. Bronze parts need no supports.
- **Generic assembly:** 1) display into front shell, 2) board onto display Pi standoffs, plug display FPC + speaker lead, 3) seat speaker in its cradle, 4) close the back shell (tongue into rabbet), 5) 4 clamp screws, 6) pins + accents.

## 1. Owl  (`owl/`)
**Outer:** 144.3 W x 126.8 H x 61.5 D (incl. tufts, wings, feet); body egg 134.0 x 115.9 x 38.5.

| part | colour | print orientation | supports |
|---|---|---|---|
| owl_front_shell | white | front face down | none |
| owl_back_shell | white | front (split) face down | tree supports under the 4 post tips and the inside of the flat back roof only |
| owl_tuft_L / R | bronze | seat face down | none |
| owl_wing_L / R | bronze | flat back down | none |
| owl_foot_L / R | bronze | bottom down | none |
| owl_pin x 8 | bronze | upright | none |

Hardware: 4 x M2.5 clamp screws = **1 x M2.5x25** (bottom-left post by the RJ45) **+ 3 x M2.5x20**; 8 printed pins. Speaker in the belly firing forward through the front-shell grille (front-shell frame + back-shell stop). USB-C "UART" port; cable exits a notch at the back-bottom.
Assembly: generic steps 1-5, then tufts (2 pins) and wings (2 pins each) into the back shell, feet (1 pin each) into the front face.
Plates: `owl/owl_white_plate1.3mf`, `owl/owl_bronze_plate1.3mf`. Renders: `owl/renders/owl_assembled_34.png` (+ back, exploded, inside, sections).

## 2. Retro TV  (`tv/`)
**Outer:** 121.7 W x 87.5 H x 34.6 D (incl. feet and side dial); box body 116.7 x 73.5 x 33.0 - the smallest body of the four. The rabbit-ear antenna, dome and dome pin have been removed; the top of the box is clean and smooth.

| part | colour | print orientation | supports |
|---|---|---|---|
| tv_front_shell | white | front down | none |
| tv_back_shell | white | back face down | none (short bridges over grille/pin holes) |
| tv_bezel | bronze | front down (flange up) | none |
| tv_dial | bronze | knurled face down, peg up | none |
| tv_foot_L / R | bronze | bottom down (integral peg) | none |

Hardware: **4 x M2.5x25** clamp screws; no printed pins; CA glue for the bezel (flange locates in the window), dial and feet pegs. Speaker on edge beside the board firing out the right side grille. USB-C "USB" port exits through the bottom between the feet.
Assembly: generic 1-5, glue bezel into the front window, dial peg into the right side, feet pegs into the bottom.
Plates: `tv/tv_white_plate1.3mf`, `tv/tv_bronze_plate1.3mf`. Renders: `tv/renders/tv_assembled_34.png` (+ front, back, exploded, inside, sections).

## 3. Pebble  (`pebble/`)
**Outer (as displayed, leaning back 8 deg on its base):** 131.0 W x 107.9 H x 48.7 D; pebble body upright 130.9 x 98.0 x 41.0.

| part | colour | print orientation | supports |
|---|---|---|---|
| pebble_front_shell | white | front down | none |
| pebble_back_shell | white | front (split) face down | tree supports inside the dome roof + under the 4 post tips |
| pebble_seam_ring | bronze | flat (1.2 mm ring) | none - print slow, use a brim |
| pebble_base | bronze | tilted top face down | none |
| pebble_pin x 2 | bronze | upright | none |

Hardware: **2 x M2.5x25** (bottom posts) **+ 2 x M2.5x20** (top posts); 2 printed pins. Speaker on edge beside the board firing out the right side. USB-C "USB" port plugs down into a pocket in the base; cable leaves through a channel at the back of the base.
Assembly: generic 1-3, seam ring between the shells, close + 4 screws, then press the base onto its 2 pins.
Plates: `pebble/pebble_white_plate1.3mf`, `pebble/pebble_bronze_plate1.3mf`. Renders: `pebble/renders/pebble_assembled_34.png`, `pebble_assembled_tilted_side.png`.

## 4. Astronaut  (`astronaut/`)
**Outer:** 146.2 W x 148.9 H x 50.2 D (incl. ears and arms); helmet 130.9 x 99.1 x 41.0; torso 96.4 (with arms) x 42.7 x 44.0.

| part | colour | print orientation | supports |
|---|---|---|---|
| astronaut_front_shell (visor) | white | front down | none |
| astronaut_back_shell (helmet dome) | white | front (split) face down | tree supports inside the dome roof, under the 4 post tips and the ear / collar-pin bosses |
| astronaut_torso (arms integral) | white | bottom down (open-top cup) | tree supports under the two hand tips only |
| astronaut_ear_L / R | bronze | flat outer face down | none |
| astronaut_collar | bronze | bottom down | none |
| astronaut_chest_plate | bronze | flat front face down | none |
| astronaut_cuff_L / R (half rings) | bronze | flat | none |
| astronaut_pin x 10 | bronze | upright | none |

Hardware: **2 x M2.5x25** (bottom posts) **+ 2 x M2.5x20** (top posts); 10 printed pins (ears 4, helmet->collar 2, collar->torso 2, chest plate 2); CA glue for the cuffs and the collar->torso joint.
Layout: display + board in the helmet exactly like the pebble; **speaker lives in the torso**, dropped into a slot behind the front wall from the open top, firing forward through the wall grille and the slotted bronze chest plate. USB-C "USB" port: the 90-degree plug passes down through the helmet floor into the collar opening; cable runs down inside the torso and exits a notch at the back-bottom. BOOT/RST paperclip holes on the right side just below the right ear.
Assembly: 1) glue cuffs into the wrist grooves, chest plate onto its 2 pins (+CA), 2) drop the speaker into its torso slot, lead up through the top, 3) glue the collar onto the torso (2 pins), 4) build the helmet (generic steps 1-5, threading the speaker lead and the USB cable through the 7 mm floor hole / plug opening), 5) ears onto 2 pins each, 6) press the helmet onto the collar's 2 pins (friction only, so the head lifts off for service). Optional: 80-100 g of steel washers hot-glued to the torso floor (see caveats).
Plates: `astronaut/astronaut_white_plate1.3mf`, `astronaut/astronaut_bronze_plate1.3mf`. Renders: `astronaut/renders/astronaut_assembled_34.png` (+ back, exploded, inside x2, 5 sections).

## Fit checks (all four)
`FIT_REPORT.md` in each folder: zero shell/hardware interference except intended contacts (back-shell post tips seating on the display's corner standoffs, glass touching the front pocket face), no accent/shell overlaps, no shell/shell overlaps, all parts inside 256^3.
Exception: **pebble back shell vs speaker 0.87 mm^3** (a sliver at the cradle - sand or scrape on assembly; not re-modelled).

## Caveats
- Display corner radius, standoff sizes, component heights, FPC fold path and the board's Pi-hole centring are estimated from drawings (see `dims.md` status A/D). Print the front shell alone first and test-fit the display + board before printing the rest.
- **Speaker is assumed** (Waveshare 8 ohm 2W Speaker (B), 30x20x6.8, PH1.25, 120 mm lead).
- A 90-degree USB-C cable is required.
- Clearances to the RJ45 and USB-A are 0.3-0.4 mm and the clamp-screw head recess is only 0.2 mm on the 25 mm posts - fine on a calibrated P1S, tight if the printer over-extrudes.
- Astronaut is top-heavy: estimated 287 g with CoM 74 mm above the table, tips forward at ~13 deg. Adding ~100 g ballast on the torso floor raises that to ~18 deg. The helmet face is a wide flat squircle because the 108 mm display sets its size.
- The back-camera formula in `finalize()` was fixed (it previously added an extra 110 deg and showed a front-left 3/4). The TV now has a true rear 3/4 view (`tv/renders/tv_back_34.png`) plus a front view (`tv/renders/tv_assembled_front.png`). The existing `*_back_34.png` for owl and pebble are still the old (front) frames until those concepts are rebuilt. The astronaut back render was already a true rear view.
