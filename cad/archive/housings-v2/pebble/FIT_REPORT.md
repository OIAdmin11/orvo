# pebble fit report

Overall: {"total_W": 131.0, "total_H": 109.6, "total_D": 41.0, "body_W": 130.9, "body_H": 98.0, "body_D": 41.0, "note": "body measured upright in the pebble frame; it leans back 8 deg on the base"}

Notes: {"clamp_screws": [{"x": -50.0, "z": -24.0, "screw": "M2.5x25", "outer_surface_y": 31.59, "head_seat_y": 30.8, "head_recess": 0.79}, {"x": -50.0, "z": 32.0, "screw": "M2.5x20", "outer_surface_y": 29.06, "head_seat_y": 25.8, "head_recess": 3.26}, {"x": 50.0, "z": -24.0, "screw": "M2.5x25", "outer_surface_y": 31.59, "head_seat_y": 30.8, "head_recess": 0.79}, {"x": 50.0, "z": 32.0, "screw": "M2.5x20", "outer_surface_y": 29.06, "head_seat_y": 25.8, "head_recess": 3.26}], "plug_port": "usb", "tilt_deg": 8.0}

## Parts (print orientation, bbox on P1S bed)
| part | colour | qty | orientation | supports | bbox X x Y x Z | fits 256^3 |
|---|---|---|---|---|---|---|
| pebble_front_shell | white | 1 | front_down | none | [130.6, 97.3, 8.5] | True |
| pebble_back_shell | white | 1 | front_down | tree supports (build plate + model): inside the dome roof and under the 4 post tips; outer surface needs none | [131.0, 97.2, 34.0] | True |
| pebble_seam_ring | bronze | 1 | front_down | none (1.2 mm flat ring; print slow, use brim) | [130.8, 96.9, 1.2] | True |
| pebble_base | bronze | 1 | tilted top face down | none | [105.3, 36.0, 12.0] | True |
| pebble_pin | bronze | 2 | upright | none | [3.0, 3.0, 7.6] | True |

## Shell vs hardware, tightest 15 (0.0 = intended seating contact or interference; see overlap)
| shell | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| pebble_back_shell | display_corner_standoffs | 0.0 | 0 |
| pebble_back_shell | speaker | 0.0 | 0.871 |
| pebble_front_shell | display | 0.01 | 0 |
| pebble_back_shell | p4_usb_a_1 | 0.324 | 0 |
| pebble_back_shell | p4_rj45 | 0.383 | 0 |
| pebble_back_shell | p4_mic | 0.6 | 0 |
| pebble_back_shell | keepout_usbc_plug | 0.6 | 0 |
| pebble_back_shell | p4_header40 | 0.8 | 0 |
| pebble_back_shell | p4_boot_rst | 0.894 | 0 |
| pebble_front_shell | keepout_fpc_fold | 1.453 | 0 |
| pebble_back_shell | display | 1.514 | 0 |
| pebble_back_shell | p4_pcb | 1.628 | 0 |
| pebble_back_shell | p4_c6uart_5v | 1.8 | 0 |
| pebble_front_shell | display_corner_standoffs | 2.285 | 0 |
| pebble_back_shell | display_pi_standoffs | 3.441 | 0 |

## Accents vs hardware, tightest 5
| accent | component | min clearance mm | overlap mm3 |
|---|---|---|---|
| pebble_base | keepout_usbc_plug | 0.8 | 0 |
| pebble_seam_ring | keepout_usbc_plug | 2.3 | 0 |
| pebble_seam_ring | display | 2.797 | 0 |
| pebble_seam_ring | display_corner_standoffs | 4.919 | 0 |
| pebble_seam_ring | speaker | 8.665 | 0 |

Accent/shell solid overlaps (should be none; pegs sit in 0.2 mm-clearance sockets): []
Shell/shell overlaps: [{'a': 'pebble_front_shell', 'b': 'pebble_back_shell', 'overlap_mm3': 0}]
3MF plates: {'white': ['pebble/pebble_white_plate1.3mf'], 'bronze': ['pebble/pebble_bronze_plate1.3mf']}
