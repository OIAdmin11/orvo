"""Shared facial features and expression state."""
from __future__ import annotations

import math
from dataclasses import dataclass, replace

from ink import (
    AMBER, BLUSH, BRONZE, BRONZE_DEEP, BRONZE_LIGHT, CREAM, CREAM_DIM,
    CX, EYE_DX, EYE_Y, INK, MOUTH_Y, cubic, Ink,
)


@dataclass
class FaceState:
    name: str = "neutral"
    eye_sx: float = 1.0
    eye_sy: float = 1.0
    lid_u: float = 0.0
    lid_l: float = 0.0
    brow_inner: float = 0.0
    brow_outer: float = 0.0
    brow_lift: float = 0.0
    pupil_x: float = 0.0
    pupil_y: float = 0.0
    pupil_s: float = 1.0
    mouth: str = "smile"
    mouth_curve: float = 22.0
    mouth_w: float = 1.0
    mouth_h: float = 1.0
    blush: float = 0.18
    rotate: float = 0.0
    sound: bool = False
    think_dots: bool = False


# Resting face used for the 12 style-concept stills (not shown on the expression sheet).
NEUTRAL = FaceState(name="neutral")

# The six expressions, in sheet order.
EXPRESSIONS = {
    "happy": FaceState(
        name="happy", lid_l=0.20, lid_u=0.06, mouth="grin", mouth_curve=36,
        blush=0.5, brow_inner=-10, brow_outer=-4, brow_lift=-4,
    ),
    "fierce": FaceState(
        name="fierce", lid_u=0.18, lid_l=0.04, brow_inner=18, brow_outer=-8,
        mouth="frown", mouth_curve=28, eye_sy=0.88, pupil_s=0.88, rotate=7,
        blush=0.08, mouth_w=0.92,
    ),
    "sleepy": FaceState(
        name="sleepy", lid_u=0.58, lid_l=0.16, mouth="smile", mouth_curve=18,
        pupil_y=8, eye_sy=0.82, blush=0.28, brow_inner=4, brow_lift=6, pupil_s=0.95,
    ),
    "talking": FaceState(
        name="talking", mouth="open", mouth_h=1.15, mouth_w=0.85,
        blush=0.22, mouth_curve=10,
    ),
    "drinking": FaceState(
        name="drinking", lid_l=0.08, lid_u=0.0, mouth="straw",
        blush=0.28, pupil_s=1.12, eye_sy=1.04, brow_inner=-10, brow_outer=-6, brow_lift=-8,
    ),
    "thinking": FaceState(
        name="thinking", pupil_x=20, pupil_y=-16, mouth="flat", lid_u=0.12,
        brow_inner=-10, brow_outer=6, blush=0.08, think_dots=True, mouth_w=0.7,
    ),
}


def blush_marks(ink: Ink, st: FaceState, y=278, dx=None, rx=36, ry=14):
    if st.blush <= 0.01:
        return
    if dx is None:
        dx = EYE_DX
    with ink.opacity(st.blush * 0.85):
        ink.ellipse(CX - dx, y, rx, ry, fill=BLUSH)
        if st.name != "drinking":
            ink.ellipse(CX + dx, y, rx, ry, fill=BLUSH)


def sound_arcs(ink: Ink, x=700, y=EYE_Y, color=CREAM_DIM):
    for r, sw in ((22, 4), (38, 3.5), (54, 3)):
        pts = []
        for j in range(18):
            a = math.radians(-32 + 64 * j / 17)
            pts.append((x + r * math.cos(a), y + r * math.sin(a)))
        ink.polyline(pts, color, sw)


def think_bubbles(ink: Ink, color=CREAM_DIM):
    for (x, y), r in zip(((610, 90), (656, 72), (708, 62)), (6.5, 9.0, 11.5)):
        ink.circle(x, y, r, fill=color)


def stroke_mouth(ink: Ink, st: FaceState, color=CREAM, thick=10, cy=None, width=128):
    cy = MOUTH_Y if cy is None else cy
    w = width * st.mouth_w
    kind = st.mouth
    if kind in ("none", "straw"):
        return
    if kind in ("flat", "line"):
        ink.line(CX - w * 0.42, cy, CX + w * 0.42, cy, color, thick)
        return
    if kind == "o":
        r = 30 * st.mouth_h
        ink.ellipse(CX, cy + 6, r * 0.92, r * 1.08, fill=INK, stroke=color, sw=thick * 0.65)
        return
    if kind == "open":
        rx, ry = 28 * st.mouth_w * 1.15, 32 * st.mouth_h
        ink.ellipse(CX, cy + 6, rx, ry, fill=INK, stroke=color, sw=thick * 0.7)
        ink.ellipse(CX, cy + 6 + ry * 0.22, rx * 0.55, ry * 0.28, fill=BRONZE_DEEP, opacity=0.55)
        return
    if kind == "grin":
        hw = w * 0.5
        dip = st.mouth_curve
        left, right = (CX - hw, cy - 2), (CX + hw, cy - 2)
        pts = cubic(left, (CX - hw * 0.3, cy - 10), (CX + hw * 0.3, cy - 10), right, 20)
        pts += cubic(right, (CX + hw * 0.55, cy + dip * 0.7), (CX - hw * 0.55, cy + dip * 0.7), left, 28)[1:]
        ink.polygon(pts, fill=INK, stroke=color, sw=thick * 0.65)
        return
    if kind == "cat":
        s = 22 * st.mouth_w
        y = cy
        ink.polyline([(CX - s * 1.7, y - 2), (CX - s * 0.85, y + 14), (CX, y + 1)], color, thick * 0.95)
        ink.polyline([(CX, y + 1), (CX + s * 0.85, y + 14), (CX + s * 1.7, y - 2)], color, thick * 0.95)
        return
    if kind == "smirk":
        pts = cubic((CX - w * 0.48, cy + 4), (CX - w * 0.1, cy - 6), (CX + w * 0.2, cy - 12), (CX + w * 0.5, cy - 10), 24)
        ink.polyline(pts, color, thick)
        return
    sign = -1 if kind == "frown" else 1
    hw = w * 0.5
    dip = st.mouth_curve * sign
    y0 = cy + (6 if sign < 0 else 0)
    pts = cubic((CX - hw, y0), (CX - hw * 0.4, y0 + dip), (CX + hw * 0.4, y0 + dip), (CX + hw, y0), 28)
    ink.polyline(pts, color, thick)


def iris_and_pupil(ink, cx, cy, iris_r, pupil_r, st: FaceState, iris=BRONZE, highlight=True, slit=False, slit_w=None):
    px, py = cx + st.pupil_x, cy + st.pupil_y
    ink.circle(cx, cy, iris_r, fill=iris)
    ink.circle(cx, cy, iris_r * 0.72, fill=BRONZE_DEEP, opacity=0.55)
    pr = pupil_r * st.pupil_s
    if slit:
        sw = slit_w or pr * 0.38
        ink.stadium(px, py, sw, pr * 1.15, fill=INK)
    else:
        ink.circle(px, py, pr, fill=INK)
    if highlight:
        hx, hy = px - pr * 0.42, py - pr * 0.45
        ink.circle(hx, hy, max(4.5, pr * 0.32), fill=CREAM)
        ink.circle(hx + pr * 0.62, hy + pr * 0.7, max(2.2, pr * 0.13), fill=CREAM, opacity=0.9)


def lid_edges(ink, opening, upper=True, lower=True, color=INK, sw=5.5):
    if not opening or len(opening) < 4:
        return
    if upper:
        top_edge = sorted(sorted(opening, key=lambda p: p[1])[:max(4, len(opening) // 2)], key=lambda p: p[0])
        if len(top_edge) >= 2:
            ink.polyline(top_edge, color, sw)
    if lower:
        bot_edge = sorted(sorted(opening, key=lambda p: -p[1])[:max(4, len(opening) // 2)], key=lambda p: p[0])
        if len(bot_edge) >= 2:
            ink.polyline(bot_edge, color, sw * 0.75)


def extras(ink, st, color=CREAM_DIM, y=EYE_Y):
    if st.sound:
        sound_arcs(ink, x=700, y=y, color=color)
    if st.think_dots:
        think_bubbles(ink, color)
    if st.name == "drinking":
        draw_ready_bull_can(ink, st)


from ink import almond, circle_pts, clean_opening, lid_edge_pts, rot_pt, stadium_pts


def draw_open_eye(
    ink, cx, cy, rx, ry, st,
    *, kind="stadium", rotate=0, sclera=CREAM, iris=BRONZE, iris_r=40, pupil_r=24,
    lash=True, lash_sw=5.5, lash_color=INK, slit=False, slit_w=None,
    always_lash=False, highlight=True, bulge=5, iris_cy=None,
):
    """Sclera + iris clipped to a clean lid aperture, plus lash lines."""
    opening = clean_opening(cx, cy, rx, ry, st.lid_u, st.lid_l, rotate, kind, bulge=bulge)
    ink.polygon(opening, fill=sclera)
    icy = cy if iris_cy is None else iris_cy

    def interior():
        iris_and_pupil(
            ink, cx, icy, iris_r=iris_r, pupil_r=pupil_r, st=st,
            iris=iris, highlight=highlight, slit=slit, slit_w=slit_w,
        )

    ink.clip_draw(opening, interior)

    def edge(y_lid, b):
        pts = lid_edge_pts(cx, cy, rx, ry, y_lid, b, kind)
        if rotate:
            pts = [rot_pt(x, y, cx, cy, rotate) for x, y in pts]
        return pts

    if lash and st.lid_u > 0.03:
        y_top = cy - ry + (2 * ry) * st.lid_u
        ink.polyline(edge(y_top, bulge), lash_color, lash_sw)
    elif lash and always_lash:
        if kind == "almond":
            shape = almond(cx, cy, rx, ry, rotate)
            ink.polyline(shape[: len(shape) // 2], lash_color, lash_sw)
        elif kind == "circle":
            import math
            pts = [
                (cx + (rx + 1) * math.cos(math.radians(a)), cy + (rx + 1) * math.sin(math.radians(a)))
                for a in range(200, 341, 4)
            ]
            if rotate:
                pts = [rot_pt(x, y, cx, cy, rotate) for x, y in pts]
            ink.polyline(pts, lash_color, lash_sw)
        else:
            import math
            pts = [
                (cx + rx * math.cos(math.radians(a)), cy - ry * abs(math.sin(math.radians(a))))
                for a in range(0, 181, 5)
            ]
            # upper stadium: left to right along the top capsule
            pts = lid_edge_pts(cx, cy, rx, ry, cy - ry + 1, 0, kind="stadium")
            if rotate:
                pts = [rot_pt(x, y, cx, cy, rotate) for x, y in pts]
            ink.polyline(pts, lash_color, lash_sw)
    if lash and st.lid_l > 0.05:
        y_bot = cy + ry - (2 * ry) * st.lid_l
        ink.polyline(edge(y_bot, -bulge * 0.7), lash_color, lash_sw * 0.75)


def _rot_cw(x, y, ox, oy, deg):
    # Image-space (y down): matches Ink.transformed(rotate_cw=deg).
    a = math.radians(deg)
    ca, sa = math.cos(a), math.sin(a)
    dx, dy = x - ox, y - oy
    return (ox + dx * ca - dy * sa, oy + dx * sa + dy * ca)


def draw_ready_bull_can(ink, st, mouth_xy=(CX, MOUTH_Y)):
    """Slim blue/silver can with a red accent, labeled READY BULL (parody name only)."""
    silver, silver_dk = "#C9D2DA", "#8E9AA6"
    blue, red = "#163A7A", "#C81D3A"
    white = "#FFFFFF"
    cw, ch = 96, 204
    cx, cy = 620, 392
    tilt = -16  # top leans toward the mouth
    # Lid hole, in unrotated can space, mouth-facing side of the top.
    hole = (cx - 8, cy - ch / 2 + 6)
    with ink.transformed(rotate_cw=tilt, origin=(cx, cy)):
        ink.rect(cx - cw / 2, cy - ch / 2, cw, ch, r=11, fill=silver)
        ink.ellipse(cx, cy - ch / 2 + 5, cw / 2 - 1, 9, fill=silver_dk)
        ink.ellipse(cx, cy - ch / 2 + 2, cw / 2 - 5, 6, fill=silver)
        ink.ellipse(cx, cy + ch / 2 - 3, cw / 2 - 2, 7, fill=silver_dk)
        lx, ly, lw, lh = cx - cw / 2 + 6, cy - ch / 2 + 34, cw - 12, ch - 60
        ink.rect(lx, ly, lw, lh, r=6, fill=blue)
        ink.rect(lx, ly, lw, 13, r=0, fill=red)
        ink.rect(lx, ly + lh - 11, lw, 11, r=0, fill=red)
        ink.rect(lx, ly + 13, lw, 2, r=0, fill=silver)
        ink.text(cx, cy - 10, "READY", size=16, fill=white, weight=700, anchor="mm")
        ink.text(cx, cy + 14, "BULL", size=26, fill=white, weight=800, anchor="mm")
        # opening the straw plugs into
        ink.circle(hole[0], hole[1], 6, fill=silver_dk)
        ink.circle(hole[0], hole[1], 3.6, fill="#1A1E22")
    mx, my = mouth_xy[0] + 18, mouth_xy[1]
    entry = _rot_cw(hole[0], hole[1], cx, cy, tilt)
    mid = (mx + (entry[0] - mx) * 0.45, my - 22)
    # Lips first, then the straw sits in the opening and runs to the can.
    ink.ellipse(mx, my, 22, 15, fill="#0B0D0E", stroke="#F4EFE4", sw=6)
    ink.polyline([(mx + 8, my), mid, entry], silver_dk, 9)
    ink.polyline([(mx + 8, my), mid, entry], silver, 6)
