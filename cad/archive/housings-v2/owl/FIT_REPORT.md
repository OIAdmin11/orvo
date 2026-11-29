# owl fit report

Overall: {"total_W": 144.3, "total_H": 126.8, "total_D": 61.5, "body_W": 134.0, "body_H": 115.9, "body_D": 38.5}

Notes: {"clamp_screws": [{"x": -50.0, "z": -24.0, "screw": "M2.5x25", "outer_surface_y": 29.99, "head_seat_y": 30.8, "head_recess": -0.81}, {"x": -50.0, "z": 32.0, "screw": "M2.5x20", "outer_surface_y": 28.06, "head_seat_y": 25.8, "head_recess": 2.26}, {"x": 50.0, "z": -24.0, "screw": "M2.5x20", "outer_surface_y": 29.99, "head_seat_y": 25.8, "head_recess": 4.19}, {"x": 50.0, "z": 32.0, "screw": "M2.5x20", "outer_surface_y": 28.06, "head_seat_y": 25.8, "head_recess": 2.26}], "plug_port": "uart"}

## Parts (print orientation, bbox on P1S bed)
| part | colour | qty | orientation | supports | bbox X x Y x Z | fits 256^3 |
|---|---|---|---|---|---|---|
| owl_front_shell | white | 1 | front_down | none | [133.7, 114.7, 8.5] | True |
| owl_back_shell | white | 1 | front_down | tree supports, 'on build plate + model': under the 4 post tips and the flat back roof (inside only; outer dome is self-supporting) | [134.0, 116.0, 31.5] | True |
| owl_tuft_L | bronze | 1 | seat face down (pin socket down) | none | [16.7, 16.5, 23.2] | True |
| owl_tuft_R | bronze | 1 | seat face down (pin socket down) | none | [16.7, 16.5, 23.2] | True |
| owl_wing_L | bronze | 1 | flat back down | none (flat back on bed) | [53.2, 25.0, 5.0] | True |
| owl_wing_R | bronze | 1 | flat back down | none (flat back on bed) | [53.2, 25.0, 5.0] | True |
| owl_foot_L | bronze | 1 | bottom_down | none | [25.8, 23.0, 8.0] | True |
| owl_foot_R | bronze | 1 | bottom_down | none | [25.8, 23.0, 8.0] | True |
| owl_pin | bronze | 8 | upright | none (3 x 7.6 mm pin) | [3.0, 3.0, 7.6] | True |

## Shell vs hardware, tightest 15 (0.0 = intended seating contact or interference; see overlap)
| shell | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| owl_back_shell | display_corner_standoffs | 0.0 | 0 |
| owl_front_shell | display | 0.01 | 0 |
| owl_back_shell | speaker | 0.2 | 0 |
| owl_back_shell | p4_usb_a_1 | 0.324 | 0 |
| owl_back_shell | p4_rj45 | 0.383 | 0 |
| owl_back_shell | p4_mic | 0.6 | 0 |
| owl_back_shell | p4_header40 | 0.8 | 0 |
| owl_back_shell | display | 1.059 | 0 |
| owl_back_shell | keepout_fpc_fold | 1.1 | 0 |
| owl_front_shell | keepout_fpc_fold | 1.453 | 0 |
| owl_back_shell | p4_pcb | 1.7 | 0 |
| owl_front_shell | speaker | 2.1 | 0 |
| owl_front_shell | display_corner_standoffs | 2.285 | 0 |
| owl_back_shell | display_pi_standoffs | 3.441 | 0 |
| owl_back_shell | p4_spk_conn | 3.7 | 0 |

## Accents vs hardware, tightest 5
| accent | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| owl_foot_L | speaker | 9.22 | 0 |
| owl_foot_R | speaker | 9.22 | 0 |
| owl_wing_L | display | 11.009 | 0 |
| owl_wing_R | display | 11.515 | 0 |
| owl_wing_L | display_corner_standoffs | 11.956 | 0 |

Accent/shell solid overlaps (should be none; pegs sit in 0.2 mm-clearance sockets): []
Shell/shell overlaps: [{'a': 'owl_front_shell', 'b': 'owl_back_shell', 'overlap_mm3': 0}]
3MF plates: {'white': ['owl/owl_white_plate1.3mf'], 'bronze': ['owl/owl_bronze_plate1.3mf']}
