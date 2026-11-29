"""Twelve face style renderers."""
from __future__ import annotations

import math
from dataclasses import replace

from ink import (
    AMBER, BMO_BG, BMO_INK, BRONZE, BRONZE_DEEP, BRONZE_LIGHT, CREAM, CREAM_DIM,
    CX, EYE_DX, EYE_Y, INK, LID, MATRIX_OFF, MATRIX_ON, MINT, MOUTH_Y,
    PIXEL_BG, PIXEL_OFF, PIXEL_ON, TEAL_BG, TEAL_BG_WARM, VISOR_BG, WHITE, W, H,
    Ink, almond, circle_pts, lid_clip, rot_pt, stadium_pts,
)
from features import (
    FaceState, blush_marks, draw_open_eye, extras, iris_and_pupil, lid_edges, stroke_mouth,
)


def style_pills(ink: Ink, st: FaceState):
    ink.background(TEAL_BG)
    ink.glow(CX, EYE_Y + 20, 300, 180, "#1C4A4E", blur=56, opacity=0.20)
    blush_marks(ink, st, y=318, dx=EYE_DX + 8)
    rx, ry = 102 * st.eye_sx, 58 * st.eye_sy
    for side in (-1, 1):
        cx, cy = CX + side * EYE_DX, EYE_Y
        rot = side * st.rotate * 0.6
        ink.glow(cx, cy, rx + 8, ry + 8, BRONZE, blur=22, opacity=0.14)
        draw_open_eye(
            ink, cx, cy, rx, ry, st, kind="stadium", rotate=rot,
            iris_r=40, pupil_r=24, lash_sw=5.5,
        )
    stroke_mouth(ink, st, color=CREAM, thick=10, width=132)
    extras(ink, st)
    ink.vignette(0.28)
    ink.glass()


def style_bmo(ink: Ink, st: FaceState):
    ink.background(BMO_BG)
    blush_marks(ink, st, y=268, dx=118, rx=32, ry=12)
    ey = EYE_Y + 4
    dx = 78
    rx, ry = 22 * st.eye_sx, 28 * st.eye_sy
    if abs(st.brow_inner) > 2 or abs(st.brow_outer) > 2 or st.brow_lift != 0:
        for side in (-1, 1):
            bx = CX + side * dx
            y = ey - ry - 16 + st.brow_lift
            ink.line(bx - side * 20, y + st.brow_inner * 0.7, bx + side * 22, y + st.brow_outer * 0.5, BMO_INK, 6)
    for side in (-1, 1):
        cx, cy = CX + side * dx, ey
        lid_squash = max(0.16, 1.0 - st.lid_u * 0.85)
        ryy = ry * lid_squash
        cy = cy + (ry - ryy) * 0.35
        ink.ellipse(cx + st.pupil_x * 0.25, cy + st.pupil_y * 0.2, rx, ryy, fill=BMO_INK)
        if st.lid_u < 0.7:
            ink.circle(cx - 6 + st.pupil_x * 0.25, cy - ryy * 0.25 + st.pupil_y * 0.2, 5, fill=CREAM, opacity=0.85)
    stroke_mouth(ink, st, color=BMO_INK, thick=8, cy=MOUTH_Y - 18, width=108)
    extras(ink, st, color=BMO_INK, y=ey)
    ink.vignette(0.08, color="#1A3A34")
    ink.glass()


def style_brows(ink: Ink, st: FaceState):
    ink.background(TEAL_BG)
    ink.glow(CX, EYE_Y + 10, 290, 170, "#1C4A4E", blur=56, opacity=0.18)
    blush_marks(ink, st, y=318, dx=EYE_DX + 16)
    base_rot = 8 + st.rotate
    rx, ry = 96 * st.eye_sx, 50 * st.eye_sy
    for side in (-1, 1):
        cx, cy = CX + side * EYE_DX, EYE_Y + 4
        rot = side * base_rot
        ink.glow(cx, cy, rx * 0.9, ry * 1.1, BRONZE, blur=18, opacity=0.12)
        draw_open_eye(
            ink, cx, cy, rx, ry, st, kind="almond", rotate=rot,
            iris_r=34, pupil_r=20, lash_sw=6, always_lash=True,
        )
        by = cy - ry - 22 + st.brow_lift
        inner = (cx - side * (rx * 0.15), by + st.brow_inner)
        mid = (cx - side * (rx * -0.15), by - 4 + (st.brow_inner + st.brow_outer) * 0.25)
        outer = (cx + side * (rx * 0.95), by + st.brow_outer - 2)
        ink.polyline([inner, mid, outer], INK, 11)
        ink.polyline(
            [(inner[0], inner[1] - 3), (mid[0], mid[1] - 3), (outer[0], outer[1] - 3)],
            BRONZE, 3.5, opacity=0.7,
        )
    mouth_st = st if st.name != "neutral" else replace(st, mouth="smile", mouth_curve=10)
    stroke_mouth(ink, mouth_st, color=CREAM, thick=9, width=120)
    extras(ink, st)
    ink.vignette(0.28)
    ink.glass()


def style_visor(ink: Ink, st: FaceState):
    ink.background(VISOR_BG)
    ink.glow(CX, EYE_Y + 8, 360, 110, "#1A3A40", blur=56, opacity=0.32)
    vw, vh = 640, 118 * ((st.eye_sy - 1) * 0.5 + 1)
    vy = EYE_Y
    vh *= max(0.38, 1.0 - st.lid_u * 0.55)
    ink.glow(CX, vy, vw * 0.48, vh * 0.7, BRONZE, blur=28, opacity=0.28)
    ink.stadium(CX, vy, vw / 2, vh / 2, fill="#0A181C", stroke=BRONZE, sw=6)
    ink.stadium(CX, vy, vw / 2 - 12, vh / 2 - 10, fill="#061014")
    y0, y1 = vy - vh / 2 + 12, vy + vh / 2 - 12
    y = y0
    with ink.opacity(0.22):
        while y < y1:
            ink.line(CX - vw / 2 + 24, y, CX + vw / 2 - 24, y, MINT, 2, cap="butt")
            y += 7
    eye_rx = 70 * st.eye_sx
    eye_ry = max(14, (vh * 0.32) * st.eye_sy)
    for side in (-1, 1):
        ex = CX + side * 150 + st.pupil_x * 0.6
        ey = vy + st.pupil_y * 0.35
        ink.glow(ex, ey, eye_rx, eye_ry * 1.4, AMBER, blur=16, opacity=0.55)
        ink.ellipse(ex, ey, eye_rx, eye_ry, fill=AMBER, opacity=0.9)
        ink.ellipse(ex, ey, 16 * st.pupil_s, eye_ry * 0.72, fill=CREAM)
        ink.ellipse(ex + 8, ey - 4, 6, 5, fill=WHITE, opacity=0.85)
    if abs(st.brow_inner) > 4 or abs(st.brow_outer) > 4:
        for side in (-1, 1):
            yb = vy - vh / 2 - 18 + st.brow_lift
            ink.line(CX + side * 80, yb + st.brow_inner * 0.4, CX + side * 210, yb + st.brow_outer * 0.3, BRONZE, 7)
    stroke_mouth(ink, st, color=BRONZE_LIGHT, thick=8, cy=MOUTH_Y + 8, width=110)
    extras(ink, st, color=BRONZE_LIGHT, y=vy)
    ink.vignette(0.30)
    ink.glass()


def style_sparkle(ink: Ink, st: FaceState):
    ink.background(TEAL_BG)
    ink.glow(CX, EYE_Y + 10, 300, 180, "#1C4A4E", blur=56, opacity=0.18)
    blush_marks(ink, st, y=330, dx=EYE_DX + 20, rx=40, ry=16)
    r = 92 * max(st.eye_sx, st.eye_sy)
    for side in (-1, 1):
        cx, cy = CX + side * 148, EYE_Y + 6
        ink.glow(cx, cy, r * 0.95, r * 0.95, BRONZE, blur=20, opacity=0.16)

        def sparkle_inside(cx=cx, cy=cy, r=r):
            iris_and_pupil(ink, cx, cy, iris_r=r * 0.62, pupil_r=r * 0.32, st=st, iris=BRONZE, highlight=False)
            px, py = cx + st.pupil_x, cy + st.pupil_y
            ink.circle(px - r * 0.22, py - r * 0.22, r * 0.16, fill=CREAM)
            ink.circle(px + r * 0.18, py + r * 0.16, r * 0.06, fill=CREAM)
            s = r * 0.07
            ink.rect(px + r * 0.08, py - r * 0.28, s * 2, s * 2, r=s * 0.4, fill=WHITE)

        # draw sclera + custom sparkle interior via opening
        from ink import clean_opening
        opening = clean_opening(cx, cy, r, r, st.lid_u, st.lid_l, 0, "circle", bulge=5)
        ink.polygon(opening, fill=CREAM)
        ink.clip_draw(opening, sparkle_inside)
        if st.lid_u > 0.03:
            from ink import lid_edge_pts
            y_top = cy - r + (2 * r) * st.lid_u
            ink.polyline(lid_edge_pts(cx, cy, r, r, y_top, 5, "circle"), INK, 6)
        else:
            pts = [
                (cx + (r + 1) * math.cos(math.radians(200 + 140 * i / 21)),
                 cy + (r + 1) * math.sin(math.radians(200 + 140 * i / 21)))
                for i in range(22)
            ]
            ink.polyline(pts, INK, 6)
        if st.lid_l > 0.05:
            from ink import lid_edge_pts
            y_bot = cy + r - (2 * r) * st.lid_l
            ink.polyline(lid_edge_pts(cx, cy, r, r, y_bot, -3.5, "circle"), INK, 4.5)
    stroke_mouth(ink, st, color=CREAM, thick=8, cy=MOUTH_Y + 4, width=90)
    extras(ink, st)
    ink.vignette(0.28)
    ink.glass()


def style_cyclops(ink: Ink, st: FaceState):
    ink.background(TEAL_BG)
    cx, cy = CX, 196
    r = 128 * ((st.eye_sx + st.eye_sy) / 2)
    ink.glow(cx, cy, r * 1.05, r * 1.05, BRONZE, blur=28, opacity=0.22)
    ink.circle(cx, cy, r + 10, fill=BRONZE_DEEP)
    draw_open_eye(
        ink, cx, cy, r, r, st, kind="circle",
        iris_r=r * 0.58, pupil_r=r * 0.30, lash_sw=7, always_lash=True,
    )
    by = cy - r - 14 + st.brow_lift
    # gentle arch; angry/inner drop still applies
    ink.polyline(
        [
            (cx - 100, by + 6 + st.brow_outer),
            (cx - 36, by - 10 + st.brow_inner * 0.25),
            (cx + 36, by - 10 + st.brow_inner * 0.25),
            (cx + 100, by + 6 + st.brow_outer),
        ],
        INK, 10,
    )
    blush_marks(ink, st, y=cy + r + 16, dx=138, rx=36, ry=14)
    stroke_mouth(ink, st, color=CREAM, thick=10, cy=MOUTH_Y + 22, width=120)
    extras(ink, st, y=cy)
    ink.vignette(0.28)
    ink.glass()



def style_cat(ink: Ink, st: FaceState):
    ink.background(TEAL_BG)
    ink.glow(CX, EYE_Y, 280, 180, "#1C4A4E", blur=56, opacity=0.18)
    blush_marks(ink, st, y=328, dx=EYE_DX + 4)
    base_rot = 10 + st.rotate
    rx, ry = 70 * st.eye_sx, 92 * st.eye_sy
    for side in (-1, 1):
        cx, cy = CX + side * EYE_DX, EYE_Y
        rot = side * base_rot
        draw_open_eye(
            ink, cx, cy, rx, ry, st, kind="almond", rotate=rot,
            iris=AMBER, iris_r=36, pupil_r=30, slit=True, slit_w=7,
            lash_sw=5, always_lash=True,
        )
        by = cy - ry * 0.55 + st.brow_lift
        ink.line(cx - side * 8, by + st.brow_inner * 0.5, cx + side * 36, by - 8 + st.brow_outer * 0.4, INK, 6)
    with ink.opacity(0.5):
        for side in (-1, 1):
            x0 = CX + side * 78
            y0 = MOUTH_Y - 4
            for dy in (-14, 0, 14):
                ink.line(x0, y0 + dy * 0.12, x0 + side * (62 + abs(dy) * 0.35), y0 + dy, CREAM_DIM, 3)
    st_m = st
    if st.name in ("happy", "neutral", "sleepy", "talking", "listening", "thinking"):
        if st.mouth not in ("o", "open", "flat", "line", "frown"):
            st_m = replace(st, mouth="cat")
    stroke_mouth(ink, st_m, color=CREAM, thick=8, cy=MOUTH_Y, width=90)
    extras(ink, st)
    ink.vignette(0.28)
    ink.glass()


def style_lids(ink: Ink, st: FaceState):
    ink.background(TEAL_BG)
    ink.glow(CX, EYE_Y + 20, 300, 170, "#1C4A4E", blur=56, opacity=0.18)
    blush_marks(ink, st, y=318, dx=EYE_DX + 6, rx=40, ry=16)
    # Heavy lids are the personality; fold expression lids on top of a base hood.
    lid_u = min(0.88, 0.46 + st.lid_u * 0.45)
    lid_l = min(0.45, 0.10 + st.lid_l * 0.45)
    if st.name == "surprised":
        lid_u, lid_l = 0.18, 0.04
    if st.name == "fierce":
        lid_u = 0.52
    st_lids = replace(st, lid_u=lid_u, lid_l=lid_l)
    rx, ry = 108 * st.eye_sx, 62 * st.eye_sy
    for side in (-1, 1):
        cx, cy = CX + side * EYE_DX, EYE_Y + 6
        rot = side * (st.rotate * 0.5 - 2)
        draw_open_eye(
            ink, cx, cy, rx, ry, st_lids, kind="stadium", rotate=rot,
            iris_r=36, pupil_r=20, lash_sw=5.5, iris_cy=cy + 6, bulge=6,
        )
    stroke_mouth(ink, st, color=CREAM, thick=9, width=124)
    extras(ink, st)
    ink.vignette(0.28)
    ink.glass()


def _pixel_cells(st: FaceState):
    lit = set()
    pupil_cells = set()

    def fill(c0, r0, w, h):
        for c in range(c0, c0 + w):
            for r in range(r0, r0 + h):
                lit.add((c, r))

    def clear(c0, r0, w, h):
        for c in range(c0, c0 + w):
            for r in range(r0, r0 + h):
                lit.discard((c, r))

    ox = 1 if st.pupil_x > 8 else (-1 if st.pupil_x < -8 else 0)
    oy = 1 if st.pupil_y > 8 else (-1 if st.pupil_y < -8 else 0)
    ew, eh = 6, 5
    if st.eye_sx > 1.04:
        ew = 7
    if st.eye_sy > 1.08:
        eh = 6
    if st.lid_u > 0.45:
        eh = 2
    elif st.lid_u > 0.2:
        eh = 3
    eyes = [10, 23] if ew == 7 else [11, 23]
    for c0 in eyes:
        r0 = 7 + (1 if eh <= 3 else 0) + (1 if eh == 2 else 0)
        fill(c0, r0, ew, eh)
        pc = c0 + 2 + ox
        pr = r0 + (1 if eh >= 4 else 0) + oy
        if eh == 2:
            pr = 8 + oy
        # mark pupils as a special solid later — keep eye fill, store pupil cells
        pupil_cells.add((pc, pr))
        pupil_cells.add((pc + 1, pr))
        if eh > 2:
            pupil_cells.add((pc, pr + 1))
            pupil_cells.add((pc + 1, pr + 1))
    if st.brow_inner > 8:
        fill(12, 5, 4, 1); fill(13, 6, 2, 1)
        fill(24, 5, 4, 1); fill(25, 6, 2, 1)
    elif st.brow_inner < -6:
        fill(11, 5, 5, 1); fill(24, 5, 5, 1)
    kind = st.mouth
    if kind == "o":
        fill(18, 16, 4, 1); fill(17, 17, 1, 2); fill(22, 17, 1, 2); fill(18, 19, 4, 1)
    elif kind == "open":
        fill(17, 16, 6, 1); fill(16, 17, 8, 2); fill(17, 19, 6, 1); clear(18, 17, 4, 2)
    elif kind == "grin":
        fill(15, 16, 10, 1); fill(14, 17, 1, 1); fill(25, 17, 1, 1); fill(15, 18, 10, 1); clear(16, 16, 8, 1)
    elif kind == "frown":
        fill(15, 18, 10, 1); fill(14, 17, 1, 1); fill(25, 17, 1, 1)
    elif kind in ("flat", "line"):
        fill(17, 17, 6, 1)
    elif kind == "cat":
        fill(18, 17, 1, 1); fill(19, 18, 1, 1); fill(20, 17, 1, 1); fill(21, 18, 1, 1); fill(22, 17, 1, 1)
    else:
        fill(16, 17, 8, 1); fill(15, 16, 1, 1); fill(24, 16, 1, 1)
    if st.think_dots:
        fill(30, 3, 1, 1); fill(32, 2, 1, 1); fill(34, 1, 2, 2)
    if st.sound:
        fill(35, 8, 1, 3); fill(37, 7, 1, 5)
    return lit, pupil_cells


def style_pixel(ink: Ink, st: FaceState):
    ink.background(PIXEL_BG)
    cell, cols, rows = 20, 40, 24
    lit, pupils = _pixel_cells(st)
    for r in range(rows):
        for c in range(cols):
            x, y = c * cell, r * cell
            if (c, r) in pupils:
                ink.rect(x + 2, y + 2, cell - 4, cell - 4, r=2, fill=INK)
            elif (c, r) in lit:
                ink.rect(x + 2, y + 2, cell - 4, cell - 4, r=2, fill=PIXEL_ON)
            else:
                ink.rect(x + 6, y + 6, cell - 12, cell - 12, r=1, fill="#141C18")
    ink.vignette(0.22)


def _matrix_cells(st: FaceState):
    lit = set()

    def fill(c0, r0, w, h):
        for c in range(c0, c0 + w):
            for r in range(r0, r0 + h):
                if 0 <= c < 32 and 0 <= r < 16:
                    lit.add((c, r))

    def clear(c0, r0, w, h):
        for c in range(c0, c0 + w):
            for r in range(r0, r0 + h):
                lit.discard((c, r))

    ox = 1 if st.pupil_x > 8 else (-1 if st.pupil_x < -8 else 0)
    oy = -1 if st.pupil_y < -8 else (1 if st.pupil_y > 8 else 0)
    eh = 5
    if st.lid_u > 0.45:
        eh = 2
    elif st.lid_u > 0.2:
        eh = 3
    if st.eye_sy > 1.08:
        eh = 6
    er0 = 3 if eh >= 5 else 4
    for c0 in (6, 18):
        fill(c0, er0, 8, eh)
        if eh >= 5:
            clear(c0, er0, 1, 1); clear(c0 + 7, er0, 1, 1)
            clear(c0, er0 + eh - 1, 1, 1); clear(c0 + 7, er0 + eh - 1, 1, 1)
        pc = c0 + 3 + ox
        pr = er0 + (1 if eh > 2 else 0) + oy
        clear(pc, pr, 2, 2 if eh > 2 else 1)
    if st.brow_inner > 8:
        fill(8, 1, 5, 1); fill(9, 2, 3, 1); fill(19, 1, 5, 1); fill(20, 2, 3, 1)
    elif st.brow_inner < -6:
        fill(7, 1, 6, 1); fill(19, 1, 6, 1)
    kind = st.mouth
    if kind == "o":
        fill(14, 11, 4, 1); fill(13, 12, 1, 2); fill(18, 12, 1, 2); fill(14, 14, 4, 1)
    elif kind == "open":
        fill(13, 11, 6, 1); fill(12, 12, 8, 2); fill(13, 14, 6, 1); clear(14, 12, 4, 2)
    elif kind == "grin":
        fill(11, 12, 10, 1); fill(10, 13, 1, 1); fill(21, 13, 1, 1); fill(11, 14, 10, 1); clear(12, 12, 8, 1)
    elif kind == "frown":
        fill(11, 13, 10, 1); fill(10, 12, 1, 1); fill(21, 12, 1, 1)
    elif kind in ("flat", "line"):
        fill(13, 12, 6, 1)
    else:
        fill(12, 12, 8, 1); fill(11, 11, 1, 1); fill(20, 11, 1, 1)
    if st.think_dots:
        fill(26, 1, 1, 1); fill(28, 0, 1, 1); fill(30, 0, 2, 2)
    if st.sound:
        fill(29, 5, 1, 3); fill(31, 4, 1, 5)
    return lit


def style_matrix(ink: Ink, st: FaceState):
    ink.background("#0A1214")
    cols, rows, pitch = 32, 16, 22
    origin_x = (W - (cols - 1) * pitch) / 2
    origin_y = (H - (rows - 1) * pitch) / 2 + 4
    lit = _matrix_cells(st)
    for r in range(rows):
        for c in range(cols):
            x = origin_x + c * pitch
            y = origin_y + r * pitch
            if (c, r) in lit:
                ink.glow(x, y, 9, 9, MATRIX_ON, blur=8, opacity=0.55)
                ink.circle(x, y, 7.2, fill=MATRIX_ON)
                ink.circle(x - 1.6, y - 1.8, 2.2, fill=CREAM, opacity=0.55)
            else:
                ink.circle(x, y, 5.2, fill=MATRIX_OFF)
    ink.vignette(0.26)


def style_bronze(ink: Ink, st: FaceState):
    ink.background(TEAL_BG_WARM)
    ink.glow(CX, EYE_Y + 10, 300, 170, BRONZE, blur=56, opacity=0.12)
    blush_marks(ink, st, y=318, dx=EYE_DX + 8, rx=32, ry=12)
    r = 78 * ((st.eye_sx + st.eye_sy) / 2)
    for side in (-1, 1):
        cx, cy = CX + side * EYE_DX, EYE_Y
        ink.glow(cx, cy, r + 6, r + 6, BRONZE, blur=16, opacity=0.36)
        # machined rings stay fully open; only the inner well lids close
        ink.circle(cx, cy, r + 8, fill=BRONZE_DEEP)
        ink.circle(cx, cy, r + 1, fill=BRONZE)
        ink.circle(cx, cy, r - 8, fill="#1A1612")
        ink.circle(cx, cy, r - 14, fill=None, stroke=BRONZE_LIGHT, sw=3)
        inner = r - 12
        st_inner = replace(st, lid_u=st.lid_u * 0.85)
        draw_open_eye(
            ink, cx, cy, inner, inner, st_inner, kind="circle",
            sclera="#1A1612", iris=BRONZE, iris_r=inner * 0.62, pupil_r=inner * 0.34,
            lash=True, lash_sw=4, lash_color=BRONZE_LIGHT,
        )
        pts = [
            (cx + (r + 3) * math.cos(math.radians(200 + 70 * i / 13)),
             cy + (r + 3) * math.sin(math.radians(200 + 70 * i / 13)))
            for i in range(14)
        ]
        ink.polyline(pts, CREAM, 3.5, opacity=0.7)
    stroke_mouth(ink, st, color=BRONZE_LIGHT, thick=9, width=120)
    extras(ink, st, color=BRONZE_LIGHT)
    ink.vignette(0.30)
    ink.glass()


def style_minimal(ink: Ink, st: FaceState):
    ink.background(TEAL_BG)
    length = 96 * st.eye_sx
    thick = 14 * st.eye_sy * max(0.22, 1.0 - st.lid_u * 0.85)
    for side in (-1, 1):
        cx = CX + side * 150 + st.pupil_x * 0.35
        cy = EYE_Y + 8 + st.pupil_y * 0.15
        rot = side * (st.rotate * 0.8 + (6 if st.brow_inner > 8 else 0) + (-4 if st.brow_inner < -6 else 0))
        ink.stadium(cx, cy, length / 2, max(3.5, thick / 2), fill=CREAM, rotate=rot)
        if abs(st.brow_inner) > 3 or abs(st.brow_outer) > 3:
            by = cy - 28 + st.brow_lift
            ink.line(cx - side * 10, by + st.brow_inner * 0.35, cx + side * (length * 0.45), by + st.brow_outer * 0.25, CREAM_DIM, 6)
    cy = MOUTH_Y
    w = 64 * st.mouth_w
    kind = st.mouth
    if kind == "o":
        ink.circle(CX, cy, 10, fill=CREAM)
    elif kind == "open":
        ink.stadium(CX, cy + 2, 12, 16, fill=CREAM)
    elif kind in ("grin", "smile"):
        from ink import cubic
        pts = cubic((CX - w, cy), (CX - w * 0.3, cy + st.mouth_curve * 0.6), (CX + w * 0.3, cy + st.mouth_curve * 0.6), (CX + w, cy), 20)
        ink.polyline(pts, CREAM, 10)
    elif kind == "frown":
        from ink import cubic
        pts = cubic((CX - w, cy + 8), (CX - w * 0.3, cy - 12), (CX + w * 0.3, cy - 12), (CX + w, cy + 8), 20)
        ink.polyline(pts, CREAM, 10)
    else:
        ink.line(CX - w * 0.7, cy, CX + w * 0.7, cy, CREAM, 10)
    extras(ink, st, color=CREAM)
    ink.vignette(0.26)
    ink.glass()


STYLES = [
    ("pills", "Pills", "Rounded capsule eyes with bronze irises — friendly and very expressive.", style_pills),
    ("bmo-dots", "BMO Dots", "Classic close-set ink dots and a line mouth on a mint screen.", style_bmo),
    ("brows", "Fierce Brows", "Almond eyes with a slight inward slant and thick brows.", style_brows),
    ("visor", "Visor", "One wide framed visor with amber scanline eyes.", style_visor),
    ("sparkle", "Sparkle", "Big round anime eyes with simple highlight sparkles.", style_sparkle),
    ("pixel", "Pixel", "Chunky 20 px grid face, Game-Boy-adjacent and easy to animate.", style_pixel),
    ("cyclops", "Cyclops", "A single large bronze-iris eye in a machined ring.", style_cyclops),
    ("cat", "Cat", "Tall pointed eyes, vertical slit pupils, and a small 'w' mouth.", style_cat),
    ("lids", "Sleepy Lids", "Heavy half-lids as the default look — calm and a little sly.", style_lids),
    ("matrix", "LED Matrix", "A 32×16 amber dot-matrix face with a faint unlit grid.", style_matrix),
    ("bronze", "Bronze Rings", "Concentric bronze rings that match the printed housing.", style_bronze),
    ("minimal", "Minimal", "Two short lines and a mouth — lots of air, quietly smart.", style_minimal),
]

EXPRESSION_STYLES = ["pills", "brows", "bronze"]
