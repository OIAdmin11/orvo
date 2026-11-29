# tv3 fit report

Overall: {"total_W": 136.8, "total_H": 92.0, "total_D": 27.9}

Notes: {"board_posts": [{"x": -43.75, "z": 25.0, "tip_y": 11.15, "head_seat_y": 21.65, "screw": "M2.5x14", "thread_engagement": 3.5, "screw_tip_y": 7.65}, {"x": -43.75, "z": -25.0, "tip_y": 11.15, "head_seat_y": 21.65, "screw": "M2.5x14", "thread_engagement": 3.5, "screw_tip_y": 7.65}, {"x": 48.25, "z": 25.0, "tip_y": 11.15, "head_seat_y": 21.65, "screw": "M2.5x14", "thread_engagement": 3.5, "screw_tip_y": 7.65}, {"x": 48.25, "z": -25.0, "tip_y": 11.15, "head_seat_y": 21.65, "screw": "M2.5x14", "thread_engagement": 3.5, "screw_tip_y": 7.65}], "shell_screws": [{"x": -60.0, "z": -25.0, "screw": "M2.5x20", "head_seat_y": 20.65, "tip_y": 0.65, "pilot_engagement": 4.25}, {"x": -60.0, "z": 25.0, "screw": "M2.5x20", "head_seat_y": 20.65, "tip_y": 0.65, "pilot_engagement": 4.25}, {"x": 60.0, "z": -25.0, "screw": "M2.5x20", "head_seat_y": 20.65, "tip_y": 0.65, "pilot_engagement": 4.25}, {"x": 60.0, "z": 25.0, "screw": "M2.5x20", "head_seat_y": 20.65, "tip_y": 0.65, "pilot_engagement": 4.25}], "mic_tubes": [{"mic": "MIC1", "x": 42.295, "z": 27.51, "tube_tip_y": 8.530000000000001, "bore": 1.8}, {"mic": "MIC2", "x": 42.295, "z": -27.34, "tube_tip_y": 8.530000000000001, "bore": 1.8}], "buttons": [{"button": "RESET", "x": -9.31, "y": 8.04, "hole": 1.8, "guide_tip_z": 31.4, "actuator_z": 30.4}, {"button": "BOOT", "x": -17.66, "y": 8.04, "hole": 1.8, "guide_tip_z": 31.4, "actuator_z": 30.4}, {"button": "POWER", "x": -26.01, "y": 8.04, "hole": 2.2, "guide_tip_z": 31.4, "actuator_z": 30.4}], "usb_slot": {"y0": 4.32, "y1": 12.32, "z0": -15.1, "z1": 15.1, "r": 0.6}, "speaker_centre": [6.0, 0.0], "speaker_pocket_inner": 34.4, "feet_x": 50.0, "dial": {"side": "left", "y": 13.0, "z": -14.0}}

## Parts (print orientation, bbox on P1S bed)
| part | colour | qty | orientation | supports | bbox X x Y x Z | fits 256^3 |
|---|---|---|---|---|---|---|
| tv3_front_shell | white | 1 | front_down | none | [131.8, 76.2, 8.8] | True |
| tv3_back_shell | white | 1 | back_down | none (slots/holes bridge; button guides have 45-deg undersides) | [131.8, 76.2, 19.0] | True |
| tv3_bezel | bronze | 1 | front_down | none (flange up) | [103.4, 66.0, 2.8] | True |
| tv3_dial | bronze | 1 | outer_face_down | none (peg up) | [13.9, 14.0, 9.0] | True |
| tv3_foot_L | bronze | 1 | bottom_down | none | [18.0, 18.0, 18.0] | True |
| tv3_foot_R | bronze | 1 | bottom_down | none | [18.0, 18.0, 18.0] | True |
| tv3_power_pin | bronze | 1 | head_down | none | [4.5, 4.5, 9.5] | True |

## Shell vs hardware, tightest 15 (0.0 = intended seating contact or interference; see overlap)
| shell | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| tv3_back_shell | standoffs | 0.0 | 0 |
| tv3_back_shell | speaker | 0.0 | 0 |
| tv3_back_shell | keepout_speaker_max | 0.0 | 0 |
| tv3_front_shell | glass | 0.2 | 0 |
| tv3_back_shell | mic_MIC1 | 0.4 | 0 |
| tv3_back_shell | mic_MIC2 | 0.4 | 0 |
| tv3_front_shell | keepout_plug_uart | 0.459 | 0 |
| tv3_front_shell | keepout_plug_otg | 0.459 | 0 |
| tv3_back_shell | keepout_plug_uart | 0.459 | 0 |
| tv3_back_shell | keepout_plug_otg | 0.459 | 0 |
| tv3_back_shell | lcd_module | 1.0 | 0 |
| tv3_back_shell | buttons | 1.0 | 0 |
| tv3_back_shell | pcb | 1.38 | 0 |
| tv3_front_shell | lcd_module | 1.95 | 0 |
| tv3_back_shell | keepout_spk_lead | 2.865 | 0 |

## Accents vs hardware, tightest 5
| accent | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| tv3_bezel | glass | 1.1 | 0 |
| tv3_bezel | lcd_module | 2.75 | 0 |
| tv3_foot_R | lcd_module | 4.277 | 0 |
| tv3_foot_L | lcd_module | 4.344 | 0 |
| tv3_foot_R | pcb | 4.653 | 0 |

Accent/shell solid overlaps (should be none; pegs sit in 0.2 mm-clearance sockets): []
Shell/shell overlaps: [{'a': 'tv3_front_shell', 'b': 'tv3_back_shell', 'overlap_mm3': 0}]
3MF plates: {'white': ['tv_white_plate1.3mf'], 'bronze': ['tv_bronze_plate1.3mf']}
