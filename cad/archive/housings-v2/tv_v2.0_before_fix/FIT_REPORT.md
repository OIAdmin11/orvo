# tv fit report

Overall: {"total_W": 121.7, "total_H": 87.5, "total_D": 34.6, "body_W": 116.7, "body_H": 73.5, "body_D": 33.0}

Notes: {"clamp_screws": [{"x": -50.0, "z": -28.0, "outer_surface_y": 31.0, "head_seat_y": 30.8, "head_recess": 0.2}, {"x": -50.0, "z": 28.0, "outer_surface_y": 31.0, "head_seat_y": 30.8, "head_recess": 0.2}, {"x": 50.0, "z": -28.0, "outer_surface_y": 31.0, "head_seat_y": 30.8, "head_recess": 0.2}, {"x": 50.0, "z": 28.0, "outer_surface_y": 31.0, "head_seat_y": 30.8, "head_recess": 0.2}], "plug_port": "usb"}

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
| tv_front_shell | display | 0.01 | 0 |
| tv_back_shell | speaker | 0.2 | 0 |
| tv_back_shell | p4_usb_a_1 | 0.324 | 0 |
| tv_back_shell | p4_rj45 | 0.383 | 0 |
| tv_back_shell | display | 0.426 | 0 |
| tv_back_shell | p4_mic | 0.6 | 0 |
| tv_back_shell | keepout_usbc_plug | 0.6 | 0 |
| tv_back_shell | p4_header40 | 0.8 | 0 |
| tv_back_shell | p4_boot_rst | 0.894 | 0 |
| tv_front_shell | keepout_fpc_fold | 1.453 | 0 |
| tv_back_shell | p4_pcb | 1.628 | 0 |
| tv_back_shell | p4_c6uart_5v | 1.8 | 0 |
| tv_front_shell | display_corner_standoffs | 2.285 | 0 |
| tv_back_shell | keepout_fpc_fold | 2.75 | 0 |

## Accents vs hardware, tightest 5
| accent | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| tv_bezel | display | 0.8 | 0 |
| tv_foot_L | p4_pcb | 4.788 | 0 |
| tv_foot_R | p4_pcb | 4.788 | 0 |
| tv_dial | display | 5.28 | 0 |
| tv_foot_L | display | 5.28 | 0 |

Accent/shell solid overlaps (should be none; pegs sit in 0.2 mm-clearance sockets): []
Shell/shell overlaps: [{'a': 'tv_front_shell', 'b': 'tv_back_shell', 'overlap_mm3': 0}]
3MF plates: {'white': ['tv/tv_white_plate1.3mf'], 'bronze': ['tv/tv_bronze_plate1.3mf']}
