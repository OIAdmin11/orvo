# astronaut fit report

Overall: {"total_W": 146.2, "total_H": 148.9, "total_D": 50.2, "helmet_W": 130.9, "helmet_H": 99.1, "helmet_D": 41.0}

Notes: {"clamp_screws": [{"x": -50.0, "z": -24.0, "screw": "M2.5x25", "outer_surface_y": 30.98, "head_seat_y": 30.8, "head_recess": 0.18}, {"x": -50.0, "z": 32.0, "screw": "M2.5x20", "outer_surface_y": 27.45, "head_seat_y": 25.8, "head_recess": 1.65}, {"x": 50.0, "z": -24.0, "screw": "M2.5x25", "outer_surface_y": 30.98, "head_seat_y": 30.8, "head_recess": 0.18}, {"x": 50.0, "z": 32.0, "screw": "M2.5x20", "outer_surface_y": 27.45, "head_seat_y": 25.8, "head_recess": 1.65}], "plug_port": "usb", "speaker": "in torso, firing forward through chest-plate slots", "speaker_y0": -0.41, "chest_plate_skin_over_pin_socket_mm": 1.88, "ear_normal": [0.927, 0.355, 0.121]}

## Parts (print orientation, bbox on P1S bed)
| part | colour | qty | orientation | supports | bbox X x Y x Z | fits 256^3 |
|---|---|---|---|---|---|---|
| astronaut_front_shell | white | 1 | front_down | none | [130.5, 96.6, 8.5] | True |
| astronaut_back_shell | white | 1 | front_down | tree supports (build plate + model): inside the dome roof, under the 4 post tips and the ear/collar-pin bosses; outer surface needs none | [131.0, 97.9, 34.0] | True |
| astronaut_torso | white | 1 | bottom_down | tree supports under the two hand tips only (cup is open-top, everything else self-supporting) | [96.4, 42.7, 44.0] | True |
| astronaut_ear_R | bronze | 1 | flat outer face down | none | [26.0, 26.0, 10.7] | True |
| astronaut_ear_L | bronze | 1 | flat outer face down | none | [26.0, 26.0, 10.7] | True |
| astronaut_collar | bronze | 1 | bottom_down | none | [100.0, 49.9, 7.0] | True |
| astronaut_chest_plate | bronze | 1 | flat front face down | none | [46.8, 32.0, 7.1] | True |
| astronaut_cuff_L | bronze | 1 | bottom_down | none | [8.8, 17.6, 4.7] | True |
| astronaut_cuff_R | bronze | 1 | bottom_down | none | [8.8, 17.6, 4.7] | True |
| astronaut_pin | bronze | 10 | upright | none (3 x 7.6 mm pin) | [3.0, 3.0, 7.6] | True |

## Shell vs hardware, tightest 15 (0.0 = intended seating contact or interference; see overlap)
| shell | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| astronaut_back_shell | display_corner_standoffs | 0.0 | 0 |
| astronaut_front_shell | display | 0.01 | 0 |
| astronaut_torso | speaker | 0.2 | 0 |
| astronaut_back_shell | p4_usb_a_1 | 0.324 | 0 |
| astronaut_back_shell | p4_rj45 | 0.383 | 0 |
| astronaut_back_shell | p4_mic | 0.6 | 0 |
| astronaut_back_shell | keepout_usbc_plug | 0.6 | 0 |
| astronaut_back_shell | p4_header40 | 0.8 | 0 |
| astronaut_back_shell | display | 1.307 | 0 |
| astronaut_front_shell | keepout_fpc_fold | 1.453 | 0 |
| astronaut_back_shell | p4_pcb | 1.7 | 0 |
| astronaut_front_shell | display_corner_standoffs | 2.285 | 0 |
| astronaut_back_shell | p4_boot_rst | 2.5 | 0 |
| astronaut_torso | keepout_usbc_plug | 2.848 | 0 |
| astronaut_back_shell | display_pi_standoffs | 3.441 | 0 |

## Accents vs hardware, tightest 5
| accent | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| astronaut_collar | keepout_usbc_plug | 1.369 | 0 |
| astronaut_chest_plate | speaker | 2.478 | 0 |
| astronaut_ear_L | display | 10.843 | 0 |
| astronaut_ear_R | display | 10.844 | 0 |
| astronaut_collar | display | 11.45 | 0 |

Accent/shell solid overlaps (should be none; pegs sit in 0.2 mm-clearance sockets): []
Shell/shell overlaps: [{'a': 'astronaut_front_shell', 'b': 'astronaut_back_shell', 'overlap_mm3': 0}, {'a': 'astronaut_front_shell', 'b': 'astronaut_torso', 'overlap_mm3': 0}, {'a': 'astronaut_back_shell', 'b': 'astronaut_torso', 'overlap_mm3': 0}]
3MF plates: {'white': ['astronaut/astronaut_white_plate1.3mf'], 'bronze': ['astronaut/astronaut_bronze_plate1.3mf']}
