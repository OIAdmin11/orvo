# tv fit report

Overall: {"total_W": 121.7, "total_H": 87.5, "total_D": 34.6, "body_W": 116.7, "body_H": 73.5, "body_D": 33.0}

Notes: {"clamp_screws": [{"x": -50.0, "z": -28.0, "outer_surface_y": 31.0, "head_seat_y": 30.8, "head_recess": 0.2}, {"x": -50.0, "z": 28.0, "outer_surface_y": 31.0, "head_seat_y": 30.8, "head_recess": 0.2}, {"x": 50.0, "z": -28.0, "outer_surface_y": 31.0, "head_seat_y": 30.8, "head_recess": 0.2}, {"x": 50.0, "z": 28.0, "outer_surface_y": 31.0, "head_seat_y": 30.8, "head_recess": 0.2}], "plug_port": "uart", "p4_posts": [{"board_hole_bx_bz": [3.5, 3.5], "x": 39.0, "z": 24.5, "post_tip_y": 12.4, "head_seat_y": 27.8, "screw": "M2.5x20"}, {"board_hole_bx_bz": [61.5, 3.5], "x": -19.0, "z": 24.5, "post_tip_y": 12.4, "head_seat_y": 27.8, "screw": "M2.5x20"}, {"board_hole_bx_bz": [3.5, 52.5], "x": 39.0, "z": -24.5, "post_tip_y": 12.4, "head_seat_y": 27.8, "screw": "M2.5x20"}, {"board_hole_bx_bz": [61.5, 52.5], "x": -19.0, "z": -24.5, "post_tip_y": 12.4, "head_seat_y": 27.8, "screw": "M2.5x20"}], "usb_slot_x_y": [24.79, 37.78, 9.57, 17.57], "feet_x": 46.5}

## Parts (print orientation, bbox on P1S bed)
| part | colour | qty | orientation | supports | bbox X x Y x Z | fits 256^3 |
|---|---|---|---|---|---|---|
| tv_front_shell | white | 1 | front_down | none | [116.7, 73.5, 8.5] | True |
| tv_back_shell | white | 1 | back_down | none (bridges over grille/pin holes only) | [116.7, 73.5, 26.0] | True |
| tv_bezel | bronze | 1 | front_down | none (flange up) | [97.6, 63.0, 2.8] | True |
| tv_dial | bronze | 1 | right_down | none (flat knurled face down, peg up) | [13.9, 14.0, 9.0] | True |
| tv_foot_L | bronze | 1 | bottom_down | none | [18.0, 18.0, 18.0] | True |
| tv_foot_R | bronze | 1 | bottom_down | none | [18.0, 18.0, 18.0] | True |

## Shell vs hardware, tightest 15 (0.0 = intended seating contact or interference; see overlap)
| shell | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| tv_back_shell | display_corner_standoffs | 0.0 | 0 |
| tv_back_shell | p4_pcb | 0.0 | 0 |
| tv_front_shell | display | 0.01 | 0 |
| tv_back_shell | p4_boot_rst | 0.1 | 0 |
| tv_back_shell | p4_usb_a_1 | 0.2 | 0 |
| tv_back_shell | p4_usb_a_2 | 0.2 | 0 |
| tv_back_shell | speaker | 0.2 | 0 |
| tv_back_shell | keepout_spk_lead | 0.2 | 0 |
| tv_back_shell | p4_usb_c_uart | 0.4 | 0 |
| tv_back_shell | display | 0.426 | 0 |
| tv_back_shell | keepout_usbc_plug | 0.5 | 0 |
| tv_back_shell | p4_mic | 0.6 | 0 |
| tv_back_shell | p4_hdr_poe | 1.0 | 0 |
| tv_back_shell | p4_header40 | 1.1 | 0 |
| tv_back_shell | p4_c6uart_5v | 1.4 | 0 |

## Accents vs hardware, tightest 5
| accent | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| tv_foot_R | keepout_usbc_plug | 0.215 | 0 |
| tv_bezel | display | 0.8 | 0 |
| tv_dial | display | 5.28 | 0 |
| tv_foot_L | display | 5.28 | 0 |
| tv_foot_R | display | 5.28 | 0 |

Accent/shell solid overlaps (should be none; pegs sit in 0.2 mm-clearance sockets): []
Shell/shell overlaps: [{'a': 'tv_front_shell', 'b': 'tv_back_shell', 'overlap_mm3': 0}]
3MF plates: {'white': ['tv/tv_white_plate1.3mf'], 'bronze': ['tv/tv_bronze_plate1.3mf']}

# v2.1 fit fixes (Retro TV, no antenna) - before / after

Only the three reported bugs were fixed. The screen opening, box size (116.7 x 73.5 x 33.0 body) and styling did not change.

## Sources
- **Waveshare official mechanical package**: `ESP32-P4-Module-DEV-KIT-20250427.zip` (PDF drawing + DXF + **STEP**), linked from
  https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT/Resources-And-Documents
  (https://files.waveshare.com/wiki/ESP32-P4-Module-DEV-KIT/ESP32-P4-Module-DEV-KIT-20250427.zip). Copies are in `refs/p4-mech/`.
  The STEP (661 solids) was imported into build123d/OCCT, placed in robot coordinates, and checked against the rebuilt shells (`verify_step_v21.py` -> `step_check_v2.1.json`).
- The drawing gives a 85 x 56 x 1.6 PCB, R3 corners, **4 x dia 3.0 holes at 3.5 mm from the edges, 58 x 49 apart**, and the USB-C centrelines at **11.2** and **11.2 + 15.8 = 27.0** mm from the hole-side edge.
- Speaker lead exit: Waveshare 8 ohm 2W Speaker (B) product photos. The lead leaves the 20 x 6.8 short end face, with a 2-pin PH1.25 plug and a 120 mm lead.
- Power/flash port: the Orvo README tells you to plug into **USB TO UART** (CH343, shows up as `/dev/ttyACM0`, 115200 console).

## 1. P4 mounting holes
| | v2.0 (before) | v2.1 (after) |
|---|---|---|
| shell features at the board's holes | **none**. The back shell never touched the board (closest approach 1.63 mm). The board hung only on the display's Pi standoffs. The only screw bosses were the 4 display clamp posts at X +/-50, Z +/-28 (100 x 56), which sit **11.5 mm** (hole bx3.5/bz3.5) to **31.2 mm** (hole bx61.5/bz3.5) from the board holes. | 4 posts on the exact hole centres X +39.0 / -19.0, Z +/-24.5 (58 x 49). OD 5.0 at the board, 7.0 boss under the back wall, tip at Y 12.4 = PCB top |
| screw | - | M2.5 x 20 from outside the back (2.8 clearance, 5.4 counterbore, head seat Y 27.8). It goes through the post and board hole and 3 mm into the display's M2.5 Pi standoff. Before the display arrives, put an M2.5 nut under the board (the tip sticks out 3 mm) |
| STEP check | - | all 4 STEP PCB holes are empty on the post axes (0 mm3 material in a dia 2.9 probe). Nearest parts to a post: 40-pin header 1.1 mm, PoE header 1.0 mm, USB TO UART receptacle 0.64 mm |

## 2. Speaker lead / plug exit
| | v2.0 (before) | v2.1 (after) |
|---|---|---|
| cradle around the 30 x 20 x 6.8 speaker (X 44-50.8, Y 7-27, Z -6..24) | rib X 42.8-43.8 (Z -6..22). The top stop at X 43.8-46.8 sat **0.2 mm** above the speaker's top end, with the clamp post **1.2 mm** above. There was a 0.4 mm gap between the stop and the post and a 2.2 x 1.0 mm slot at the rib top. **No opening was 3 mm or more**, so the PH1.25 plug (about 4.5 x 3.2) couldn't get out | top stop moved to X 47.2-50.3 (merged under the clamp post, still 0.2 mm above the speaker). The exit channel is **X 42.5-47.2 (4.7 mm) x Y 14-28.8 (14.8 mm)**, open from the speaker's top end (Z 24) to the top wall (Z 34.55) |
| route to the SPK connector | not modelled. The connector was placed at bx 66.9 / bz 10.3 | 4 x 3 mm keep-out `keepout_spk_lead`: up the channel, over the top P4 post (Z 29-33), down over the 40-pin header (Y 21.2-24.2), then across the board (Z 15-19, Y 16.6-19.6) to the connector's +X face. The connector is at **bx 64.4-68.5, bz 7.8-15.5** (STEP, Molex 1.25 mm 2-pin), robot X -26.1..-22.0, Z 12.5..20.2. Path is about 90 mm, against a 120 mm lead. Shell clearance is 0.2 mm or more everywhere |

## 3. USB-C cable slot in the bottom
| | v2.0 (before) | v2.1 (after) |
|---|---|---|
| port aligned to | "USB" (native P4 USB, assumed bx 27.3, STEP says 27.015) | **"USB TO UART"** (power + flashing, /dev/ttyACM0), bx **11.215** |
| slot X (centre / extent) | 15.2 / 8.1..22.3 (14.2 wide). The USB TO UART receptacle (X 26.5..36.1) was **16.1 mm** off-centre and fully outside the slot | **31.29** / 24.79..37.78 (13.0 wide = 12 mm overmold + 0.5 per side) |
| slot Y (depth) | centre 14.0 (port assumed 1.6 above PCB top) / 9.4..18.6 | centre **13.57** (STEP: receptacle shell -0.91..+3.25 about PCB top, centre +1.17) / 9.57..17.57 (8.0 = 7 mm overmold + 0.5 per side) |
| board height | PCB 10.8..12.4 on the display's 5.0 mm Pi standoffs | unchanged, now also fixed by the post tips at 12.4. The STEP receptacle (Y 11.49..15.65) sits 1.9 mm inside the slot at top and bottom |
| port face to wall | - | the receptacle face is at Z -29.08 (1.08 past the PCB edge), the inner bottom is at Z -34.55, and the wall is 2.2 thick |
| feet | X +/-42. With the slot moved, the right foot cone would hit a 90-degree plug body by up to 3.8 mm | X **+/-46.5** (symmetric, 0.215 mm clear of the 20 mm plug keep-out). The foot top gets a 1.2 mm fill so it follows the bottom corner radius |

A straight USB-C plug still can't fit, because the feet are 14 mm tall. Use a 90-degree "up/down angle" USB-C cable, as before.

## Board data corrected from the STEP (same file, data only)
- USB-A ports are **stacked doubles, 16.2 mm tall** (v2.0 assumed 7.0). Their top is at Y 28.6, which is 0.2 mm under the back inner wall: it fits, but with no margin.
- RJ45 is 13.3 tall (was 13.5). Mic centre is bx 67.26 / bz 2.8 (was 67.0 / 2.1), and the mic tube was re-centred. BOOT / RST are at bz 36.4 / 42.6 (were 37.2 / 42.1), and the pin guides were moved. 40-pin header is bx 7.1-57.9. PoE and HOST/DEVICE headers were added.
- `lib/orvo_common.py` is shared. The astronaut, owl and pebble outputs were **not** rebuilt and keep their v2.0 data.

## Still to verify on the bench
- Print-to-print tolerance: the posts and the display's Pi standoffs both seat the board, so if the shell prints a bit long, sand the post tips.
- The display isn't here yet, so the Pi-standoff thread depth (3 mm engagement assumed) hasn't been measured.
- Speaker: the 2030 "(B)" model is still an assumption. Its lead must come out of the end facing the top of the TV, and the board header is a Molex-1.25 2-pin (the speaker plug is PH1.25).
- The 90-degree plug body length (20 mm keep-out assumed).
