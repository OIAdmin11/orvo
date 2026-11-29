# TV v3 fit check vs Waveshare STEP (board-20260411.stp, 1220 solids)

## Printed parts vs every board solid (exact OCCT boolean)
| part | board solids within 2.5 mm | min clearance mm (solid) | overlap mm3 |
|---|---|---|---|
| tv3_front_shell | 2 | 0.2 (0) | 0.0 |
| tv3_back_shell | 55 | 0.0 (1216) | 0.0 |
| tv3_bezel | 1 | 1.1 (0) | 0.0 |
| tv3_dial | 0 | >2.5 (-) | 0 |
| tv3_foot_L | 0 | >2.5 (-) | 0 |
| tv3_foot_R | 0 | >2.5 (-) | 0 |
| tv3_power_pin | 2 | 0.048 (583) | 0.0 |

**Total board/housing overlap: 0.0 mm3** (0.0 min clearance on the back shell = post tips seated on the standoffs)

## Speaker, plugs, lead vs board and shells
| item | vs board min mm / overlap | front shell min / overlap | back shell min / overlap |
|---|---|---|---|
| speaker_nominal_30x30x5 | >3.0 / 0.0 | 22.081 / 0.0 | 0.0 / 0 |
| speaker_max_34x34x6.8 | >3.0 / 0.0 | 19.431 / 0.0 | 0.0 / 0 |
| speaker_alt_2030_30x20x6.8 | >3.0 / 0.0 | 25.484 / 0.0 | 0.0 / 0 |
| plug_uart_12x7x20 | 0.002 / 0.0 | 0.459 / 0.0 | 0.459 / 0.0 |
| plug_otg_12x7x20 | 0.001 / 0.0 | 0.459 / 0.0 | 0.459 / 0.0 |
| spk_plug | 0.002 / 0.0 | 9.838 / 0.0 | 6.55 / 0.0 |
| spk_lead | 1.17 / 0.0 | 14.546 / 0.0 | 2.865 / 0.0 |

## Alignment
```
{
 "board_posts": [
  {
   "post_axis_xz": [
    -43.75,
    25.0
   ],
   "standoff_centre_xz": [
    -43.758,
    25.0
   ],
   "offset_mm": 0.008,
   "standoff_back_y": 11.15,
   "post_tip_y": 11.15
  },
  {
   "post_axis_xz": [
    -43.75,
    -25.0
   ],
   "standoff_centre_xz": [
    -43.754,
    -25.0
   ],
   "offset_mm": 0.004,
   "standoff_back_y": 11.15,
   "post_tip_y": 11.15
  },
  {
   "post_axis_xz": [
    48.25,
    25.0
   ],
   "standoff_centre_xz": [
    48.242,
    25.008
   ],
   "offset_mm": 0.012,
   "standoff_back_y": 11.15,
   "post_tip_y": 11.15
  },
  {
   "post_axis_xz": [
    48.25,
    -25.0
   ],
   "standoff_centre_xz": [
    48.246,
    -24.992
   ],
   "offset_mm": 0.009,
   "standoff_back_y": 11.15,
   "post_tip_y": 11.15
  }
 ],
 "standoff_pattern_mm": [
  92.004,
  50.008
 ],
 "pattern_offset_to_USB_end_mm": 2.244,
 "screw_path_probe": [
  {
   "xz": [
    -43.75,
    25.0
   ],
   "material_in_dia2_screw_path_mm3": 0.0
  },
  {
   "xz": [
    -43.75,
    -25.0
   ],
   "material_in_dia2_screw_path_mm3": 0.0
  },
  {
   "xz": [
    48.25,
    25.0
   ],
   "material_in_dia2_screw_path_mm3": 0.0001
  },
  {
   "xz": [
    48.25,
    -25.0
   ],
   "material_in_dia2_screw_path_mm3": -0.0001
  }
 ],
 "screw_tip_to_lcd_module_or_glass_mm": [
  3.59,
  3.59,
  3.59,
  3.59
 ],
 "mic_tubes": [
  {
   "mic": "MIC1",
   "tube_axis_xz": [
    42.295,
    27.51
   ],
   "mic_centre_xz": [
    42.292,
    27.508
   ],
   "offset_mm": 0.004,
   "mic_top_y": 8.13,
   "tube_tip_y": 8.530000000000001
  },
  {
   "mic": "MIC2",
   "tube_axis_xz": [
    42.295,
    -27.34
   ],
   "mic_centre_xz": [
    42.296,
    -27.342
   ],
   "offset_mm": 0.003,
   "mic_top_y": 8.13,
   "tube_tip_y": 8.530000000000001
  }
 ],
 "usb_c": [
  {
   "port": "uart",
   "receptacle_centre_yz": [
    8.32,
    8.598
   ],
   "receptacle_face_x": 54.948,
   "slot_margin_around_receptacle_shell": {
    "y_lo": 1.92,
    "y_hi": 1.92,
    "z_lo": null,
    "z_hi": 1.71
   },
   "plug_12x7_margin_per_side": {
    "y": 0.5,
    "z_outer": 0.5
   },
   "wall_outer_x": 65.9,
   "face_to_outside_mm": 10.95
  },
  {
   "port": "otg",
   "receptacle_centre_yz": [
    8.32,
    -8.602
   ],
   "receptacle_face_x": 54.949,
   "slot_margin_around_receptacle_shell": {
    "y_lo": 1.92,
    "y_hi": 1.92,
    "z_lo": 1.71,
    "z_hi": null
   },
   "plug_12x7_margin_per_side": {
    "y": 0.5,
    "z_outer": 0.5
   },
   "wall_outer_x": 65.9,
   "face_to_outside_mm": 10.95
  }
 ],
 "buttons": [
  {
   "button": "RESET",
   "actuator_centre_xy": [
    -9.309,
    8.039
   ],
   "actuator_top_z": 30.404,
   "hole_axis_xy": [
    -9.31,
    8.04
   ],
   "offset_mm": 0.002,
   "hole_d": 1.8
  },
  {
   "button": "BOOT",
   "actuator_centre_xy": [
    -17.659,
    8.039
   ],
   "actuator_top_z": 30.403,
   "hole_axis_xy": [
    -17.66,
    8.04
   ],
   "offset_mm": 0.002,
   "hole_d": 1.8
  },
  {
   "button": "POWER",
   "actuator_centre_xy": [
    -26.009,
    8.039
   ],
   "actuator_top_z": 30.402,
   "hole_axis_xy": [
    -26.01,
    8.04
   ],
   "offset_mm": 0.002,
   "hole_d": 2.2
  }
 ],
 "speaker_lead": {
  "header_bbox": [
   28.362,
   34.122,
   7.15,
   11.5,
   24.142,
   28.942
  ],
  "plug_entry": "from -Z (board centre side)",
  "routed_length_mm_from_speaker_plusX_edge": 30.3,
  "included_lead_mm_reported": 50,
  "slack_mm": 19.7
 }
}
```
