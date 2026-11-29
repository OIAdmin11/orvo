#!/usr/bin/env python3
"""v2 BMO-inspired desk-robot faces. Flat seafoam, ink features, no cheeks, no human eyes."""
from __future__ import annotations

import math
import sys
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from canvas import (  # noqa: E402
    BEZEL, BEZEL_DARK, CX, EYE_DX, EYE_Y, GEIST, H, INK, MOUTH_Y, SEAFOAM,
    SHEET_BG, SHEET_INK, SHEET_MUTED, W, Ink, cubic, rgb, stadium_pts,
)

STYLES_DIR = ROOT / "styles"
EXPR_DIR = ROOT / "expressions"
SVG_STYLES = ROOT / "svg" / "styles"
SVG_EXPR = ROOT / "svg" / "expressions"

# Six expressions, sheet order
EXPRESSIONS = ("happy", "fierce", "sleepy", "talking", "drinking", "thinking")

LABELS = {
    "happy": "Happy",
    "fierce": "Fierce",
    "sleepy": "Sleepy",
    "talking": "Talking",
    "drinking": "Drinking",
    "thinking": "Thinking",
}


def font(size, weight=400):
    f = ImageFont.truetype(GEIST, size)
    f.set_variation_by_axes([weight])
    return f


def text_size(draw, text, fnt):
    b = draw.textbbox((0, 0), text, font=fnt)
    return b[2] - b[0], b[3] - b[1]


# ---------------------------------------------------------------------------
# Shared mouths (simple ink strokes / fills — no lips, no tongue shading)
# ---------------------------------------------------------------------------

def mouth_smile(ink, cy=MOUTH_Y, w=118, dip=28, thick=12):
    hw = w / 2
    pts = cubic((CX - hw, cy), (CX - hw * 0.4, cy + dip), (CX + hw * 0.4, cy + dip), (CX + hw, cy), 28)
    ink.polyline(pts, INK, thick)


def mouth_frown(ink, cy=MOUTH_Y, w=78, dip=9, thick=12):
    """Shallow frown — cute-fierce, not a scowl."""
    hw = w / 2
    pts = cubic((CX - hw, cy + 5), (CX - hw * 0.4, cy - dip), (CX + hw * 0.4, cy - dip), (CX + hw, cy + 5), 28)
    ink.polyline(pts, INK, thick)


def mouth_flat(ink, cy=MOUTH_Y, w=72, thick=12):
    ink.line(CX - w / 2, cy, CX + w / 2, cy, INK, thick)


def mouth_wave(ink, cy=MOUTH_Y, w=90, amp=8, thick=11):
    pts = []
    for i in range(25):
        t = i / 24
        x = CX - w / 2 + w * t
        y = cy + amp * math.sin(t * math.pi * 2)
        pts.append((x, y))
    ink.polyline(pts, INK, thick)


def mouth_open_d(ink, cy=MOUTH_Y, w=90, h=48, thick=0):
    """Sideways D / open smile: flat-ish top, deep bottom curve, filled ink."""
    hw, hh = w / 2, h / 2
    left, right = (CX - hw, cy - 4), (CX + hw, cy - 4)
    pts = cubic(left, (CX - hw * 0.25, cy - 10), (CX + hw * 0.25, cy - 10), right, 16)
    pts += cubic(right, (CX + hw * 0.55, cy + h * 0.85), (CX - hw * 0.55, cy + h * 0.85), left, 24)[1:]
    ink.polygon(pts, fill=INK)


def mouth_open_o(ink, cy=MOUTH_Y, rx=20, ry=24):
    ink.ellipse(CX, cy, rx, ry, fill=INK)


def mouth_triangle(ink, cy=MOUTH_Y, w=36, h=28):
    ink.polygon([(CX, cy + h / 2), (CX - w / 2, cy - h / 2), (CX + w / 2, cy - h / 2)], fill=INK)


def _rot_cw(x, y, ox, oy, deg):
    a = math.radians(deg)
    ca, sa = math.cos(a), math.sin(a)
    dx, dy = x - ox, y - oy
    return (ox + dx * ca - dy * sa, oy + dx * sa + dy * ca)


def draw_ready_bull_can(ink, mouth_xy=(CX + 16, MOUTH_Y)):
    """Slim blue/silver can, red accent bars, READY BULL parody — no logo/bulls/sun."""
    silver, silver_dk = "#C9D2DA", "#8E9AA6"
    blue, red, white = "#163A7A", "#C81D3A", "#FFFFFF"
    cw, ch = 92, 196
    cx, cy = 622, 392
    tilt = -16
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
        ink.text(cx, cy - 10, "READY", size=15, fill=white, weight=700, anchor="mm")
        ink.text(cx, cy + 14, "BULL", size=25, fill=white, weight=800, anchor="mm")
        ink.circle(hole[0], hole[1], 6, fill=silver_dk)
        ink.circle(hole[0], hole[1], 3.6, fill=INK)
    mx, my = mouth_xy
    entry = _rot_cw(hole[0], hole[1], cx, cy, tilt)
    mid = (mx + (entry[0] - mx) * 0.45, my - 22)
    ink.ellipse(mx, my, 20, 14, fill=INK)
    ink.polyline([(mx + 8, my), mid, entry], silver_dk, 9)
    ink.polyline([(mx + 8, my), mid, entry], silver, 6)


def look_offset(expr):
    """Screen-space shift for thinking (look up-right). Others stay put."""
    if expr == "thinking":
        return 22, -18
    return 0, 0


# ---------------------------------------------------------------------------
# Style 1 — Dots (classic BMO)
# ---------------------------------------------------------------------------

def style_dots(ink: Ink, expr: str):
    ink.background(SEAFOAM)
    ox, oy = look_offset(expr)
    dx, ey = EYE_DX, EYE_Y + oy
    for side in (-1, 1):
        cx = CX + side * dx + ox
        if expr == "happy":
            # squash to short upward arcs (closed-happy)
            hw, dip, thick = 22, 16, 12
            pts = cubic((cx - hw, ey + 4), (cx - hw * 0.35, ey - dip), (cx + hw * 0.35, ey - dip), (cx + hw, ey + 4), 18)
            ink.polyline(pts, INK, thick)
        elif expr == "fierce":
            # inner-low tilt ( \ / ) — determined, still cute
            rot = side * 18
            ink.stadium(cx, ey, 15, 24, fill=INK, rotate=rot)
        elif expr == "sleepy":
            ink.line(cx - 22, ey, cx + 22, ey, INK, 12)
        else:
            # talking / drinking / thinking: solid oval dots
            s = 1.06 if expr == "drinking" else 1.0
            ink.ellipse(cx, ey, 21 * s, 27 * s, fill=INK)
    if expr == "happy":
        mouth_smile(ink, dip=30, w=124)
    elif expr == "fierce":
        mouth_frown(ink, w=76, dip=9)
    elif expr == "sleepy":
        mouth_smile(ink, dip=14, w=90, thick=11)
    elif expr == "talking":
        mouth_open_d(ink, w=92, h=50)
    elif expr == "drinking":
        draw_ready_bull_can(ink, (CX + 16, MOUTH_Y))
    elif expr == "thinking":
        mouth_flat(ink, w=64)


# ---------------------------------------------------------------------------
# Style 2 — Capsules (vertical)
# ---------------------------------------------------------------------------

def style_capsules(ink: Ink, expr: str):
    ink.background(SEAFOAM)
    ox, oy = look_offset(expr)
    dx, ey = 86, EYE_Y + oy
    for side in (-1, 1):
        cx = CX + side * dx + ox
        if expr == "happy":
            ink.stadium(cx, ey + 2, 30, 14, fill=INK)
        elif expr == "fierce":
            # tilt inward at the top ( \ / )
            ink.stadium(cx, ey, 14, 30, fill=INK, rotate=side * 16)
        elif expr == "sleepy":
            ink.stadium(cx, ey, 30, 7, fill=INK)
        elif expr == "drinking":
            ink.stadium(cx, ey, 15, 34, fill=INK)
        else:
            ink.stadium(cx, ey, 15, 30, fill=INK)
    if expr == "happy":
        mouth_smile(ink, dip=28, w=120)
    elif expr == "fierce":
        mouth_frown(ink, w=76, dip=9)
    elif expr == "sleepy":
        mouth_smile(ink, dip=12, w=86, thick=11)
    elif expr == "talking":
        mouth_open_d(ink, w=88, h=46)
    elif expr == "drinking":
        draw_ready_bull_can(ink, (CX + 16, MOUTH_Y))
    elif expr == "thinking":
        mouth_wave(ink, w=80, amp=7)


# ---------------------------------------------------------------------------
# Style 3 — Arcs  ( ^ ^  /  lines )
# ---------------------------------------------------------------------------

def style_arcs(ink: Ink, expr: str):
    ink.background(SEAFOAM)
    ox, oy = look_offset(expr)
    dx, ey = 84, EYE_Y + oy
    thick = 13
    for side in (-1, 1):
        cx = CX + side * dx + ox
        if expr == "happy":
            # high caret-like arcs
            hw, dip = 24, 20
            pts = cubic((cx - hw, ey + 8), (cx - 6, ey - dip), (cx + 6, ey - dip), (cx + hw, ey + 8), 18)
            ink.polyline(pts, INK, thick)
        elif expr == "fierce":
            # inverted shallow arcs, inner end lower — a cute glare
            hw, dip = 24, 14
            # inner (toward center) is lower
            inner_x = cx - side * hw
            outer_x = cx + side * hw
            pts = cubic((outer_x, ey - 6), (cx + side * 6, ey + dip), (cx - side * 6, ey + dip + 4), (inner_x, ey + 10), 18)
            ink.polyline(pts, INK, thick)
        elif expr == "sleepy":
            ink.line(cx - 24, ey, cx + 24, ey, INK, thick)
        elif expr == "thinking":
            # smaller arcs, shifted
            hw, dip = 20, 12
            pts = cubic((cx - hw, ey + 4), (cx - 5, ey - dip), (cx + 5, ey - dip), (cx + hw, ey + 4), 16)
            ink.polyline(pts, INK, thick)
        elif expr in ("talking", "drinking"):
            # flatter, wider arcs than happy, so they read as open eyes
            hw, dip = 26, 10
            pts = cubic((cx - hw, ey + 2), (cx - 8, ey - dip), (cx + 8, ey - dip), (cx + hw, ey + 2), 16)
            ink.polyline(pts, INK, thick)
        else:
            hw, dip = 22, 15
            pts = cubic((cx - hw, ey + 6), (cx - 6, ey - dip), (cx + 6, ey - dip), (cx + hw, ey + 6), 16)
            ink.polyline(pts, INK, thick)
    if expr == "happy":
        mouth_smile(ink, dip=30, w=122)
    elif expr == "fierce":
        mouth_frown(ink, w=80, dip=12)
    elif expr == "sleepy":
        mouth_smile(ink, dip=12, w=86, thick=11)
    elif expr == "talking":
        mouth_open_d(ink, w=90, h=48)
    elif expr == "drinking":
        draw_ready_bull_can(ink, (CX + 16, MOUTH_Y))
    elif expr == "thinking":
        mouth_flat(ink, w=60)


# ---------------------------------------------------------------------------
# Style 4 — Pixel
# ---------------------------------------------------------------------------

def _pix(ink, c, r, origin, cell, fill=INK):
    x, y = origin[0] + c * cell, origin[1] + r * cell
    ink.rect(x, y, cell, cell, r=0, fill=fill)


def _pix_block(ink, c0, r0, w, h, origin, cell, fill=INK):
    for c in range(c0, c0 + w):
        for r in range(r0, r0 + h):
            _pix(ink, c, r, origin, cell, fill)


def style_pixel(ink: Ink, expr: str):
    ink.background(SEAFOAM)
    cell = 16
    # 50 x 30 grid; face centered
    # origin so that a 50-col grid is centered: (800-50*16)/2 = 0. Use 16px cells, 50x30 = 800x480 exact.
    origin = (0, 0)
    # eyes around cols 18 and 29, rows 10-14
    ox = 1 if expr == "thinking" else 0
    oy = -1 if expr == "thinking" else 0
    left, right = 17 + ox, 29 + ox
    er = 11 + oy

    if expr == "happy":
        for c0 in (left, right):
            _pix_block(ink, c0, er + 1, 5, 2, origin, cell)
    elif expr == "fierce":
        # mirrored stairs, inner corner dropped
        # left:  ##### / ##### /    ##
        _pix_block(ink, left, er, 5, 2, origin, cell)
        _pix_block(ink, left + 3, er + 2, 2, 1, origin, cell)
        _pix_block(ink, right, er, 5, 2, origin, cell)
        _pix_block(ink, right, er + 2, 2, 1, origin, cell)
    elif expr == "sleepy":
        for c0 in (left, right):
            _pix_block(ink, c0, er + 1, 6, 1, origin, cell)
    elif expr == "drinking":
        for c0 in (left, right):
            _pix_block(ink, c0, er, 4, 5, origin, cell)
    else:
        # talking / thinking: 4x5 solid blocks
        for c0 in (left, right):
            _pix_block(ink, c0, er, 4, 5, origin, cell)

    # mouths, pixel, centered around col 22-28, row 19-22
    mc, mr = 22, 19
    if expr == "happy":
        _pix_block(ink, 21, 20, 8, 1, origin, cell)
        _pix(ink, 20, 19, origin, cell)
        _pix(ink, 29, 19, origin, cell)
    elif expr == "fierce":
        _pix_block(ink, 22, 20, 6, 1, origin, cell)
        _pix(ink, 21, 21, origin, cell)
        _pix(ink, 28, 21, origin, cell)
    elif expr == "sleepy":
        _pix_block(ink, 22, 20, 6, 1, origin, cell)
        _pix(ink, 21, 19, origin, cell)
        _pix(ink, 28, 19, origin, cell)
    elif expr == "talking":
        # symmetric open U
        _pix_block(ink, 22, 19, 6, 1, origin, cell)
        _pix_block(ink, 21, 20, 1, 2, origin, cell)
        _pix_block(ink, 28, 20, 1, 2, origin, cell)
        _pix_block(ink, 22, 22, 6, 1, origin, cell)
    elif expr == "thinking":
        _pix_block(ink, 23, 20, 4, 1, origin, cell)
        # three think pixels upper right
        _pix(ink, 36, 6, origin, cell)
        _pix(ink, 38, 4, origin, cell)
        _pix_block(ink, 40, 2, 2, 2, origin, cell)
    elif expr == "drinking":
        draw_ready_bull_can(ink, (CX + 16, MOUTH_Y))


# ---------------------------------------------------------------------------
# Style 5 — Chevrons  > <
# ---------------------------------------------------------------------------

def _chevron(ink, cx, cy, pointing_right, w=34, h=40, thick=13, flatten=0.0, drop_inner=0.0):
    """A single chevron. pointing_right True means '>'."""
    sign = 1 if pointing_right else -1
    # flatten 0 = sharp, 1 = almost a line (mid point less deep)
    depth = w * (1.0 - 0.75 * flatten)
    mid_x = cx + sign * depth
    mid_y = cy + drop_inner
    top = (cx - sign * (w * 0.15), cy - h / 2)
    bot = (cx - sign * (w * 0.15), cy + h / 2)
    mid = (mid_x, mid_y)
    ink.polyline([top, mid, bot], INK, thick)


def style_chevrons(ink: Ink, expr: str):
    ink.background(SEAFOAM)
    ox, oy = look_offset(expr)
    dx, ey = 90, EYE_Y + oy
    for side in (-1, 1):
        cx = CX + side * dx + ox
        # left eye is '>', right eye is '<'  (pointing inward)
        point_right = side < 0
        if expr == "happy":
            # shallower, slightly wider, a bit like a soft > <
            _chevron(ink, cx, ey, point_right, w=32, h=28, flatten=0.35, drop_inner=-6)
        elif expr == "fierce":
            _chevron(ink, cx, ey, point_right, w=34, h=38, flatten=0.0, drop_inner=7)
        elif expr == "sleepy":
            # very shallow inward chevrons, still read as > < but almost dashes
            _chevron(ink, cx, ey, point_right, w=28, h=14, flatten=0.55, drop_inner=0)
        elif expr == "drinking":
            _chevron(ink, cx, ey, point_right, w=34, h=36, flatten=0.15, drop_inner=-2)
        else:
            _chevron(ink, cx, ey, point_right, w=34, h=38, flatten=0.1, drop_inner=0)
    if expr == "sleepy":
        # overwrite with clean flats if the flattened chevron is messy — already short
        pass
    if expr == "happy":
        mouth_smile(ink, dip=28, w=118)
    elif expr == "fierce":
        mouth_frown(ink, w=78, dip=12)
    elif expr == "sleepy":
        mouth_flat(ink, w=76, thick=12)
    elif expr == "talking":
        mouth_open_d(ink, w=90, h=48)
    elif expr == "drinking":
        draw_ready_bull_can(ink, (CX + 16, MOUTH_Y))
    elif expr == "thinking":
        mouth_wave(ink, w=76, amp=7)


# ---------------------------------------------------------------------------
# Style 6 — Screens (rounded squares)
# ---------------------------------------------------------------------------

def style_screens(ink: Ink, expr: str):
    ink.background(SEAFOAM)
    ox, oy = look_offset(expr)
    dx, ey = 92, EYE_Y + oy
    for side in (-1, 1):
        cx = CX + side * dx + ox
        if expr == "happy":
            ink.rect(cx - 32, ey - 14, 64, 28, r=10, fill=INK)
        elif expr == "fierce":
            # trapezoid, inner top dropped (angled 'fierce' screen)
            s = side
            # inner is toward center, so inner x = cx - s*...
            # left eye (s=-1): inner is the right side
            iw, ow = 26, 28
            top_in = ey - 8
            top_out = ey - 22
            bot = ey + 22
            inner_x = cx - s * iw
            outer_x = cx + s * ow
            pts = [
                (outer_x, top_out),
                (inner_x, top_in),
                (inner_x, bot),
                (outer_x, bot),
            ]
            ink.polygon(pts, fill=INK)
        elif expr == "sleepy":
            ink.rect(cx - 34, ey - 6, 68, 12, r=6, fill=INK)
        elif expr == "drinking":
            ink.rect(cx - 26, ey - 26, 52, 52, r=12, fill=INK)
        else:
            ink.rect(cx - 24, ey - 24, 48, 48, r=12, fill=INK)
    if expr == "happy":
        mouth_smile(ink, dip=28, w=120)
    elif expr == "fierce":
        mouth_frown(ink, w=82, dip=13)
    elif expr == "sleepy":
        mouth_smile(ink, dip=12, w=88, thick=11)
    elif expr == "talking":
        mouth_open_d(ink, w=92, h=50)
    elif expr == "drinking":
        draw_ready_bull_can(ink, (CX + 16, MOUTH_Y))
    elif expr == "thinking":
        mouth_flat(ink, w=62)


STYLES = [
    ("dots", "Dots", "Classic BMO solid-ink ovals that squash to arcs, lines, or tilted capsules.", style_dots),
    ("capsules", "Capsules", "Tall rounded bars that flatten, tilt, or stretch with the mood.", style_capsules),
    ("arcs", "Arcs", "Thick caret strokes — ^ ^ when happy, inverted when fierce, dashes when sleepy.", style_arcs),
    ("pixel", "Pixel", "Chunky on-the-grid ink blocks on the seafoam screen.", style_pixel),
    ("chevrons", "Chevrons", "Inward > < marks that sharpen, flatten, or soften.", style_chevrons),
    ("screens", "Screens", "Rounded-square 'display' eyes that squeeze, slant, or go leaf-thin.", style_screens),
]


def render_face(style_key, expr, png_path, svg_path):
    meta = {s[0]: s for s in STYLES}[style_key]
    crisp = style_key == "pixel"
    ink = Ink(bg=SEAFOAM, crisp=crisp)
    meta[3](ink, expr)
    return ink.finish(png_path, svg_path)


def framed_thumb(face: Image.Image, tw, th, bezel=10, radius=22):
    inner_w, inner_h = tw - bezel * 2, th - bezel * 2
    face_resized = face.convert("RGBA").resize((inner_w, inner_h), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    d = ImageDraw.Draw(canvas, "RGBA")
    d.rounded_rectangle([0, 0, tw - 1, th - 1], radius=radius, fill=rgb(BEZEL_DARK) + (255,))
    d.rounded_rectangle([1, 1, tw - 2, th - 2], radius=radius - 1, fill=rgb(BEZEL) + (255,))
    d.rounded_rectangle(
        [bezel - 2, bezel - 2, tw - bezel + 1, th - bezel + 1],
        radius=max(4, radius - bezel + 2),
        fill=rgb(BEZEL_DARK) + (255,),
    )
    mask = Image.new("L", (inner_w, inner_h), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        [0, 0, inner_w - 1, inner_h - 1], radius=max(3, radius - bezel), fill=255
    )
    canvas.paste(face_resized, (bezel, bezel), mask)
    return canvas


def make_sheet(images):
    cols, rows = 6, 6
    thumb_w, thumb_h = 340, 204
    bezel, gap_x, gap_y = 8, 16, 52
    left = 176
    pad_x, pad_top, pad_bot = 40, 128, 44
    width = pad_x + left + cols * thumb_w + (cols - 1) * gap_x + pad_x
    height = pad_top + rows * (thumb_h + gap_y) + pad_bot
    img = Image.new("RGB", (width, height), rgb(SHEET_BG))
    d = ImageDraw.Draw(img)
    title_f, sub_f, label_f, side_f = font(48, 600), font(20, 400), font(17, 500), font(20, 600)
    title = "BMO-style Faces"
    sub = "Flat seafoam screen  ·  ink features  ·  no cheeks  ·  emotion from shape, not brows or lids"
    tw, _ = text_size(d, title, title_f)
    d.text(((width - tw) / 2, 32), title, font=title_f, fill=rgb(SHEET_INK))
    sw, _ = text_size(d, sub, sub_f)
    d.text(((width - sw) / 2, 88), sub, font=sub_f, fill=rgb(SHEET_MUTED))
    for r, (key, name, _desc, _fn) in enumerate(STYLES):
        y = pad_top + r * (thumb_h + gap_y)
        nw, nh = text_size(d, name, side_f)
        d.text((pad_x + (left - 16 - nw), y + (thumb_h - nh) / 2), name, font=side_f, fill=rgb(SHEET_INK))
        for c, ename in enumerate(EXPRESSIONS):
            x = pad_x + left + c * (thumb_w + gap_x)
            thumb = framed_thumb(images[(key, ename)], thumb_w, thumb_h, bezel=bezel, radius=18)
            img.paste(thumb, (x, y), thumb)
            lab = LABELS[ename]
            lw, _ = text_size(d, lab, label_f)
            d.text((x + (thumb_w - lw) / 2, y + thumb_h + 10), lab, font=label_f, fill=rgb(SHEET_MUTED))
    path = ROOT / "expressions-v2-sheet.png"
    img.save(path, "PNG", optimize=True)
    return path


def make_zip():
    zpath = ROOT / "faces-v2.zip"
    with zipfile.ZipFile(zpath, "w", compression=zipfile.ZIP_DEFLATED) as z:
        for p in sorted(ROOT.rglob("*")):
            if p.is_file() and p.name != "faces-v2.zip" and p.suffix.lower() in {".png", ".svg", ".py"}:
                if "__pycache__" in p.parts:
                    continue
                z.write(p, p.relative_to(ROOT))
    return zpath


def main():
    for p in (STYLES_DIR, EXPR_DIR, SVG_STYLES, SVG_EXPR):
        p.mkdir(parents=True, exist_ok=True)
    images = {}
    print("Rendering v2 faces…")
    for i, (key, name, _desc, _fn) in enumerate(STYLES, 1):
        # style still = talking (the most 'resting BMO' open-eyed look) for a standalone concept card
        rest = "talking" if key != "arcs" else "talking"
        png = STYLES_DIR / f"{i:02d}-{key}.png"
        svg = SVG_STYLES / f"{i:02d}-{key}.svg"
        # Use a calm open-eyed pose for the style card: talking eyes without the open mouth.
        # Actually talking has an open mouth. For style cards, use a mid pose:
        # We'll render 'talking' eyes but that's confusing. Render a dedicated 'rest' for style
        # cards only — not one of the six. User asked each of the six expressions + a sheet.
        # Style folder: use happy? Or the most iconic. I'll use the talking *eye* with a smile
        # as the "character" card by rendering happy for arcs/dots and talking-eyes...
        # Simplest: style card = happy for recognition, plus all six in expressions/.
        # Better iconic rest: dots as solid ovals + slight smile. That's closest to BMO at rest.
        # I'll add a local 'rest' render for style cards only (smile + default eyes),
        # not listed on the expression sheet.
        im = render_face(key, "rest" if False else _rest_for_card(key), png, svg)
        print(f"  style {png.name}")
        for ename in EXPRESSIONS:
            epng = EXPR_DIR / f"{key}-{ename}.png"
            esvg = SVG_EXPR / f"{key}-{ename}.svg"
            eim = render_face(key, ename, epng, esvg)
            images[(key, ename)] = eim
            print(f"    {epng.name}")
    print("Composing sheet…")
    sheet = make_sheet(images)
    z = make_zip()
    print(f"  {sheet}  ({sheet.stat().st_size/1024:.0f} KB, {Image.open(sheet).size})")
    print(f"  {z}  ({z.stat().st_size/1024:.0f} KB)")


def _rest_for_card(key):
    """Style card uses the 'talking' eye shapes with a mild smile, except we just pick talking
    as a recognizable full face — actually use a mid expression. Happy is very BMO. Use talking
    for 'open eyes + character mouth'. I'll use 'talking' for filled-eye styles and 'happy' for arc.
    """
    # A calm 'presenting' face: default eyes + slight smile, implemented as a pseudo expr
    # We'll just use 'happy' for the card — it's the most BMO. No: user may want to see default
    # dots. I'll implement 'calm' in each style... quicker: render talking for style cards.
    return "talking"


if __name__ == "__main__":
    main()
