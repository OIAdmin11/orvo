"""v3 face parts: layout constants and the shapes every expression is built from
(eyes, mouths, the Ready Bull can). Used by generate_v3.py."""
from __future__ import annotations

import math

from canvas import CX, INK, SEAFOAM, cubic

# Big BMO-like layout on 800x480
EYE_Y = 198
EYE_DX = 118          # center-to-center / 2
OVAL_RX, OVAL_RY = 52, 70   # 104 x 140 px
MOUTH_Y = 360
STROKE = 17



def ellipse_pts(cx, cy, rx, ry, n=64):
    return [
        (cx + rx * math.cos(math.radians(a)), cy + ry * math.sin(math.radians(a)))
        for a in range(0, 360, max(1, 360 // n))
    ]


def rounded_rect_pts(x, y, w, h, r, n=10):
    r = min(r, w / 2, h / 2)
    corners = [
        (x + w - r, y + r, -90, 0),
        (x + w - r, y + h - r, 0, 90),
        (x + r, y + h - r, 90, 180),
        (x + r, y + r, 180, 270),
    ]
    pts = []
    for ox, oy, a0, a1 in corners:
        for i in range(n + 1):
            a = math.radians(a0 + (a1 - a0) * i / n)
            pts.append((ox + r * math.cos(a), oy + r * math.sin(a)))
    return pts


def diamond(cx, cy, r):
    return [(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)]


# ---------------------------------------------------------------------------
# Mouths — wide, thick, simple
# ---------------------------------------------------------------------------

def mouth_smile(ink, cx=CX, cy=MOUTH_Y, w=260, dip=46, thick=STROKE):
    hw = w / 2
    pts = cubic((cx - hw, cy), (cx - hw * 0.38, cy + dip), (cx + hw * 0.38, cy + dip), (cx + hw, cy), 32)
    ink.polyline(pts, INK, thick)


def mouth_frown(ink, cx=CX, cy=MOUTH_Y, w=180, dip=12, thick=STROKE):
    hw = w / 2
    pts = cubic((cx - hw, cy + 6), (cx - hw * 0.4, cy - dip), (cx + hw * 0.4, cy - dip), (cx + hw, cy + 6), 28)
    ink.polyline(pts, INK, thick)


def mouth_flat(ink, cx=CX, cy=MOUTH_Y, w=140, thick=STROKE):
    ink.line(cx - w / 2, cy, cx + w / 2, cy, INK, thick)


def mouth_open_d(ink, cx=CX, cy=MOUTH_Y, w=250, h=110):
    hw = w / 2
    left, right = (cx - hw, cy - 8), (cx + hw, cy - 8)
    pts = cubic(left, (cx - hw * 0.25, cy - 18), (cx + hw * 0.25, cy - 18), right, 18)
    pts += cubic(right, (cx + hw * 0.55, cy + h * 0.88), (cx - hw * 0.55, cy + h * 0.88), left, 28)[1:]
    ink.polygon(pts, fill=INK)


def mouth_sip(ink, cx, cy, rx=28, ry=20):
    ink.ellipse(cx, cy, rx, ry, fill=INK)


# ---------------------------------------------------------------------------
# Eyes
# ---------------------------------------------------------------------------

def tall_ovals(ink, cx=CX, ey=EYE_Y, dx=EYE_DX, rx=OVAL_RX, ry=OVAL_RY, ox=0, oy=0):
    for side in (-1, 1):
        ink.ellipse(cx + side * dx + ox, ey + oy, rx, ry, fill=INK)


def happy_arcs(ink, cx=CX, ey=EYE_Y, dx=EYE_DX):
    """Ovals squash into big upward arcs."""
    hw, dip, thick = 68, 50, 18
    for side in (-1, 1):
        ex = cx + side * dx
        pts = cubic((ex - hw, ey + 16), (ex - 18, ey - dip), (ex + 18, ey - dip), (ex + hw, ey + 16), 28)
        ink.polyline(pts, INK, thick)


def sleepy_pills(ink, cx=CX, ey=EYE_Y, dx=EYE_DX):
    for side in (-1, 1):
        ink.stadium(cx + side * dx, ey + 8, 90, 20, fill=INK)


def fierce_ovals(ink, cx=CX, ey=EYE_Y, dx=EYE_DX, rx=OVAL_RX, ry=OVAL_RY):
    """Tall ovals with a clean angled flat top — inner corner lower, still cute."""
    for side in (-1, 1):
        ex = cx + side * dx
        ink.ellipse(ex, ey, rx, ry, fill=INK)
        # outer is high, inner is lower (side=-1 left eye: outer is the left edge)
        x_out = ex + side * (rx + 14)
        x_in = ex - side * (rx + 14)
        y_out = ey - ry + 8
        y_in = ey - ry + 44
        ink.polygon(
            [
                (x_out, y_out),
                (x_in, y_in),
                (x_in, ey - ry - 60),
                (x_out, ey - ry - 60),
            ],
            fill=SEAFOAM,
        )


# ---------------------------------------------------------------------------
# Ready Bull can — slim 250 ml energy-drink trade-dress *feel*, original marks
# ---------------------------------------------------------------------------

def _rot_cw(x, y, ox, oy, deg):
    a = math.radians(deg)
    ca, sa = math.cos(a), math.sin(a)
    dx, dy = x - ox, y - oy
    return (ox + dx * ca - dy * sa, oy + dx * sa + dy * ca)


def draw_ready_bull_can(ink, mouth_xy, can_cx=620, can_cy=300, cw=176, ch=410, tilt=-22):
    """Tall slim can: silver rim, blue/silver diagonal argyle, red/yellow mid banner,
    bold red READY BULL. No bulls, no sun disc, no Red Bull wordmark."""
    SILVER = "#D5DDE6"
    SILVER_LT = "#F4F7FA"
    SILVER_DK = "#8B97A3"
    BLUE = "#002E7A"
    BLUE_DK = "#001B4E"
    YELLOW = "#FFD100"
    RED = "#D01018"
    RED_DK = "#9A0B11"

    hole = (can_cx - 12, can_cy - ch / 2 + 20)
    body_x, body_y = can_cx - cw / 2, can_cy - ch / 2 + 22
    body_w, body_h = cw, ch - 36
    body_pts = rounded_rect_pts(body_x, body_y, body_w, body_h, 16)

    # Diagonal divide: lower-left blue, upper-right silver
    x_a, y_a = body_x - 4, body_y + body_h * 0.10
    x_b, y_b = body_x + body_w + 4, body_y + body_h * 0.82
    blue_poly = [
        (body_x - 40, body_y - 40),
        (x_a, y_a),
        (x_b, y_b),
        (body_x + body_w + 40, body_y + body_h + 40),
        (body_x - 40, body_y + body_h + 40),
    ]
    silver_poly = [
        (body_x - 40, body_y - 40),
        (body_x + body_w + 40, body_y - 40),
        (body_x + body_w + 40, body_y + body_h + 40),
        (x_b, y_b),
        (x_a, y_a),
    ]

    def scatter_diamonds(color, radius=11.5, step=34):
        # Diamonds sit ON the field with visible gaps — halves stay distinct.
        y = body_y - step
        row = 0
        while y < body_y + body_h + step:
            x = body_x - step + (row % 2) * (step / 2)
            while x < body_x + body_w + step:
                ink.polygon(diamond(x, y, radius), fill=color)
                x += step
            y += step * 0.5
            row += 1

    with ink.transformed(rotate_cw=tilt, origin=(can_cx, can_cy)):
        ink.ellipse(can_cx, can_cy + ch / 2 - 10, cw / 2 - 1, 12, fill=SILVER_DK)
        ink.rect(body_x, body_y, body_w, body_h, r=16, fill=SILVER)

        def paint_body():
            # blue field + silver diamonds
            def blue_half():
                ink.polygon(blue_poly, fill=BLUE)
                scatter_diamonds(SILVER_LT, radius=9.5, step=48)
            ink.clip_draw(blue_poly, blue_half)
            def silver_half():
                ink.polygon(silver_poly, fill=SILVER)
                scatter_diamonds(BLUE, radius=9.5, step=48)
            ink.clip_draw(silver_poly, silver_half)
            ink.line(x_a, y_a, x_b, y_b, SILVER_LT, 6)
            ink.line(x_a, y_a, x_b, y_b, BLUE, 2)
            # silver neck + bottom chime so it reads as a slim can
            ink.rect(body_x - 4, body_y - 2, body_w + 8, 26, fill=SILVER)
            ink.rect(body_x - 4, body_y + 22, body_w + 8, 3, fill=SILVER_DK)
            ink.rect(body_x - 4, body_y + body_h - 20, body_w + 8, 24, fill=SILVER)

        ink.clip_draw(body_pts, paint_body)

        # red/yellow banner across the middle (a plate, not a sun)
        bw, bh = cw - 14, 108
        bx, by = can_cx - bw / 2, can_cy - 16
        ink.rect(bx - 4, by - 4, bw + 8, bh + 8, r=13, fill=RED_DK)
        ink.rect(bx, by, bw, bh, r=11, fill=YELLOW)
        ink.rect(bx, by, bw, 11, r=0, fill=RED)
        ink.rect(bx, by + bh - 11, bw, 11, r=0, fill=RED)
        ink.text(can_cx, can_cy + 8, "READY", size=24, fill=RED, weight=800, anchor="mm")
        ink.text(can_cx, can_cy + 40, "BULL", size=36, fill=RED, weight=800, anchor="mm")

        # silver lid
        ink.ellipse(can_cx, can_cy - ch / 2 + 18, cw / 2 + 2, 17, fill=SILVER_DK)
        ink.ellipse(can_cx, can_cy - ch / 2 + 14, cw / 2 - 1, 14, fill=SILVER)
        ink.ellipse(can_cx, can_cy - ch / 2 + 12, cw / 2 - 9, 8, fill=SILVER_LT)
        ink.ellipse(can_cx + 2, can_cy - ch / 2 + 12, 12, 5.5, fill=SILVER_DK)
        ink.ellipse(can_cx + 2, can_cy - ch / 2 + 12, 6, 2.6, fill=SILVER_LT)
        ink.circle(hole[0], hole[1], 8, fill=SILVER_DK)
        ink.circle(hole[0], hole[1], 4.6, fill="#1A221F")
        # body outline, clipped to nothing extra
        ink.polyline(body_pts, SILVER_DK, 2.5, close=True)

    mx, my = mouth_xy
    entry = _rot_cw(hole[0], hole[1], can_cx, can_cy, tilt)
    mid = (mx + (entry[0] - mx) * 0.46, my - 12)
    mouth_sip(ink, mx, my, rx=36, ry=26)
    ink.polyline([(mx + 16, my), mid, entry], SILVER_DK, 12)
    ink.polyline([(mx + 16, my), mid, entry], SILVER, 8)
    return entry



# ---------------------------------------------------------------------------
# Face
# ---------------------------------------------------------------------------
