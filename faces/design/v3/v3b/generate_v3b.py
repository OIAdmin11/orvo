#!/usr/bin/env python3
"""v3b — Sleepy and Thinking variants with more character, same v3 oval language."""
from __future__ import annotations

import math
import sys
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parent))

from canvas import (  # noqa: E402
    BEZEL, BEZEL_DARK, CX, CY, GEIST, H, INK, SEAFOAM, SHEET_BG, SHEET_INK,
    SHEET_MUTED, W, Ink, cubic, rot_pt,
)

# Same big BMO-like layout as v3
EYE_Y = 198
EYE_DX = 118
OVAL_RX, OVAL_RY = 52, 70
MOUTH_Y = 360
STROKE = 17

VARIANTS = (
    "sleepy-yawn",
    "sleepy-cap",
    "sleepy-bubble",
    "thinking-ponder",
    "thinking-bubble",
    "thinking-scratch",
)

LABELS = {
    "sleepy-yawn": "Sleepy A  ·  Yawn & Z’s",
    "sleepy-cap": "Sleepy B  ·  Night cap",
    "sleepy-bubble": "Sleepy C  ·  Moon & bubble",
    "thinking-ponder": "Thinking A  ·  Chin tap",
    "thinking-bubble": "Thinking B  ·  Lightbulb",
    "thinking-scratch": "Thinking C  ·  Head scratch",
}


def font(size, weight=400):
    f = ImageFont.truetype(GEIST, size)
    f.set_variation_by_axes([weight])
    return f


def text_size(draw, text, fnt):
    b = draw.textbbox((0, 0), text, font=fnt)
    return b[2] - b[0], b[3] - b[1]


# ---------------------------------------------------------------------------
# Shared shapes
# ---------------------------------------------------------------------------

def lid_y(ex, ey, rx, ry, sag, slant, dip, x):
    """Slightly bowed, maybe slanted eyelid line."""
    t = (x - (ex - rx)) / max(1e-6, 2 * rx)
    t = max(0.0, min(1.0, t))
    return ey - ry + ry * 2 * sag + dip * math.sin(t * math.pi) + slant * (1 - 2 * t)


def droopy_oval(ink, ex, ey, rx=OVAL_RX, ry=OVAL_RY, sag=0.24, slant=0, dip=8, n=64):
    """Tall ink oval with a sagging flat lid — built as a solid polygon (no seafoam erase)."""
    def y_lid(x):
        return lid_y(ex, ey, rx, ry, sag, slant, dip, x)

    raw = []
    for i in range(n):
        a = math.radians(-90 + 360 * i / n)
        raw.append((ex + rx * math.cos(a), ey + ry * math.sin(a)))

    def below(x, y):
        return y >= y_lid(x) - 0.3

    flags = [below(x, y) for x, y in raw]
    start = None
    for i in range(n):
        if (not flags[i - 1]) and flags[i]:
            start = i
            break
    if start is None:
        ink.ellipse(ex, ey, rx, ry, fill=INK)
        return
    body = []
    i = start
    while flags[i % n]:
        body.append(raw[i % n])
        i += 1
        if i - start >= n:
            break
    x0, x1 = body[-1][0], body[0][0]
    lid = []
    steps = 14
    for k in range(steps + 1):
        tt = k / steps
        x = x0 + (x1 - x0) * tt
        lid.append((x, y_lid(x)))
    ink.polygon(body + lid, fill=INK)


def teardrop(ink, cx, cy, r=16):
    """Ink drool: circular bowl plus a clean pointed cap."""
    ink.circle(cx, cy, r, fill=INK)
    ink.polygon(
        [
            (cx - r * 0.92, cy - r * 0.25),
            (cx, cy - r * 1.6),
            (cx + r * 0.92, cy - r * 0.25),
        ],
        fill=INK,
    )


def letter_z(ink, x, y, size, rot=18, thick=None):
    """Blocky cartoon Z as three thick strokes, rotated around its center."""
    if thick is None:
        thick = max(8, size * 0.22)
    hw, hh = size * 0.48, size * 0.52
    raw = [
        (x - hw, y - hh),
        (x + hw, y - hh),
        (x - hw, y + hh),
        (x + hw, y + hh),
    ]
    pts = [rot_pt(px, py, x, y, rot) for px, py in raw]
    ink.polyline(pts, INK, thick)


def crescent_moon(ink, cx, cy, r=44, punch=0.78, ox=16, oy=-10):
    ink.circle(cx, cy, r, fill=INK)
    ink.circle(cx + ox, cy + oy, r * punch, fill=SEAFOAM)


def star4(ink, cx, cy, r):
    """Simple 4-point ink star (two axis diamonds)."""
    pts = [
        (cx, cy - r),
        (cx + r * 0.28, cy - r * 0.28),
        (cx + r, cy),
        (cx + r * 0.28, cy + r * 0.28),
        (cx, cy + r),
        (cx - r * 0.28, cy + r * 0.28),
        (cx - r, cy),
        (cx - r * 0.28, cy - r * 0.28),
    ]
    ink.polygon(pts, fill=INK)


def wavy_mouth(ink, cx, cy, w=220, amp=16, thick=STROKE, dip=8):
    """Drooping wavy mouth — a tired squiggle."""
    hw = w / 2
    # slight overall droop plus two waves
    pts = []
    n = 28
    for i in range(n + 1):
        t = i / n
        x = cx - hw + w * t
        wave = math.sin(t * math.pi * 2) * amp
        droop = dip * math.sin(t * math.pi)
        pts.append((x, cy + wave + droop))
    ink.polyline(pts, INK, thick)


def mouth_o(ink, cx, cy, rx=22, ry=26, sw=0, fill=True):
    if fill and sw == 0:
        ink.ellipse(cx, cy, rx, ry, fill=INK)
    else:
        ink.ellipse(cx, cy, rx, ry, fill=None, stroke=INK, sw=sw or STROKE)


def yawn_o(ink, cx, cy, rx=46, ry=62, sw=20):
    """Big open yawn: thick ink ring, seafoam hole."""
    ink.ellipse(cx, cy, rx, ry, fill=INK)
    ink.ellipse(cx, cy, max(6, rx - sw), max(6, ry - sw), fill=SEAFOAM)


def night_cap(ink, cx, cy):
    """Floppy night-cap fully on-canvas: cone, band, pom-pom, seafoam stripe."""
    band_w, band_h = 168, 36
    base_y = cy
    left, right = cx - band_w / 2, cx + band_w / 2
    # tip flops left but stays on screen (cy is already mid-forehead)
    tip = (cx - 92, cy - 86)
    left_side = cubic((left + 10, base_y + 4), (cx - 50, cy - 28), (cx - 82, cy - 62), tip, 16)
    right_side = cubic(tip, (cx + 4, cy - 70), (cx + 54, cy - 24), (right - 10, base_y + 4), 16)
    ink.polygon(left_side + right_side[1:], fill=INK)
    ink.rect(cx - band_w / 2, base_y - 4, band_w, band_h, r=16, fill=INK)
    ink.rect(cx - band_w / 2 + 12, base_y + 8, band_w - 24, 12, r=6, fill=SEAFOAM)
    ink.circle(tip[0] - 8, tip[1] - 2, 22, fill=INK)


def stubby_hand(ink, palm, fingers, thumb=None, wrist=None):
    """palm=(cx,cy,rx,ry); fingers=list of (cx,cy,rx,ry,rot); optional thumb, wrist line."""
    if wrist:
        (x1, y1), (x2, y2), thick = wrist
        ink.line(x1, y1, x2, y2, INK, thick)
    cx, cy, rx, ry = palm
    ink.ellipse(cx, cy, rx, ry, fill=INK)
    if thumb:
        tx, ty, trx, try_, trot = thumb
        ink.stadium(tx, ty, trx, try_, fill=INK, rotate=trot)
    for fx, fy, frx, fry, frot in fingers:
        ink.stadium(fx, fy, frx, fry, fill=INK, rotate=frot)


def lightbulb(ink, cx, cy, r=32):
    """Simple ink lightbulb pictogram: glass, U filament, base, short rays."""
    for deg in (-48, 0, 48):
        a = math.radians(deg - 90)
        ink.line(
            cx + math.cos(a) * (r + 8),
            cy + math.sin(a) * (r + 8),
            cx + math.cos(a) * (r + 20),
            cy + math.sin(a) * (r + 20),
            INK, 6,
        )
    ink.circle(cx, cy, r, fill=INK)
    ink.circle(cx, cy - 1, r - 10, fill=SEAFOAM)
    # U filament
    ink.polyline(
        [(cx - 10, cy - 6), (cx - 8, cy + 8), (cx, cy + 12), (cx + 8, cy + 8), (cx + 10, cy - 6)],
        INK, 4,
    )
    ink.rect(cx - 11, cy + r - 8, 22, 14, r=3, fill=INK)
    ink.rect(cx - 16, cy + r + 5, 32, 14, r=4, fill=INK)


def thought_bubble(ink, cx, cy, rx=92, ry=78):
    """Thick-stroke thought bubble (seafoam fill) with two leading puffs."""
    ink.ellipse(cx, cy, rx, ry, fill=SEAFOAM, stroke=INK, sw=10)
    # leading puffs — drawn after so they sit on the bubble edge cleanly
    return


def motion_arcs(ink, cx, cy, r=36, n=3, sw=6, span=50, start=-80):
    """Short scratch / tap motion lines."""
    for i in range(n):
        rr = r + i * 14
        a0 = math.radians(start + i * 8)
        a1 = math.radians(start + span + i * 6)
        pts = []
        steps = 10
        for k in range(steps + 1):
            a = a0 + (a1 - a0) * k / steps
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
        ink.polyline(pts, INK, sw - i)


# ---------------------------------------------------------------------------
# Faces
# ---------------------------------------------------------------------------

def face_sleepy_yawn(ink):
    """Nodding-off yawn: tall droopy uneven lids, big O, drool, growing Z’s, slight tilt."""
    with ink.transformed(rotate_cw=8, origin=(CX, CY + 20)):
        droopy_oval(ink, CX - EYE_DX, EYE_Y + 2, sag=0.22, slant=6, dip=8)
        droopy_oval(ink, CX + EYE_DX, EYE_Y + 20, sag=0.28, slant=-7, dip=9)
        yawn_o(ink, CX - 6, MOUTH_Y + 4, rx=50, ry=66, sw=20)
        teardrop(ink, CX + 48, MOUTH_Y + 86, r=15)
        ink.circle(CX + 56, MOUTH_Y + 124, 9, fill=INK)
    letter_z(ink, 612, 188, 36, rot=16, thick=9)
    letter_z(ink, 668, 128, 54, rot=22, thick=12)
    letter_z(ink, 738, 64, 80, rot=28, thick=16)


def face_sleepy_cap(ink):
    """Cozy bedtime: heavier droopy lids, wavy mouth, floppy night-cap, head tilt."""
    with ink.transformed(rotate_cw=8, origin=(CX, CY + 16)):
        night_cap(ink, CX - 20, 118)
        droopy_oval(ink, CX - EYE_DX - 2, EYE_Y + 14, sag=0.30, slant=5, dip=8)
        droopy_oval(ink, CX + EYE_DX + 4, EYE_Y + 30, sag=0.36, slant=-6, dip=9)
        wavy_mouth(ink, CX + 8, MOUTH_Y + 10, w=236, amp=18, thick=18, dip=3)


def face_sleepy_bubble(ink):
    """Deep sleep: heavy uneven half-ovals, short mouth, snot bubble, moon and stars."""
    droopy_oval(ink, CX - EYE_DX, EYE_Y + 10, rx=56, ry=62, sag=0.38, slant=4, dip=7)
    droopy_oval(ink, CX + EYE_DX, EYE_Y + 28, rx=56, ry=58, sag=0.44, slant=-5, dip=8)
    # short sleepy mouth, kept left so the bubble can hang off the right corner
    wavy_mouth(ink, CX - 24, MOUTH_Y + 6, w=140, amp=7, thick=17, dip=6)
    bx, by = CX + 70, MOUTH_Y - 8
    ink.circle(bx, by, 40, fill=None, stroke=INK, sw=10)
    ink.circle(bx - 14, by - 14, 8, fill=None, stroke=INK, sw=5)
    ink.circle(bx + 48, by + 30, 17, fill=None, stroke=INK, sw=7)
    crescent_moon(ink, 692, 108, r=50, punch=0.76, ox=18, oy=-12)
    star4(ink, 610, 68, 16)
    star4(ink, 750, 178, 12)
    star4(ink, 638, 170, 8)


def face_thinking_ponder(ink):
    """Hmm…: one tall glance-up oval, one squint, mouth pushed aside, finger on chin."""
    ink.ellipse(CX - EYE_DX + 16, EYE_Y - 22, 50, 76, fill=INK)
    ink.ellipse(CX + EYE_DX + 24, EYE_Y - 6, 58, 28, fill=INK)
    # puckered o clearly above the finger, with a gap so they don't merge
    ink.ellipse(CX + 22, 322, 24, 28, fill=INK)
    ink.line(480, 530, 450, 500, INK, 36)
    ink.ellipse(428, 478, 42, 46, fill=INK)
    ink.stadium(440, 418, 16, 38, fill=INK, rotate=10)
    ink.stadium(400, 462, 14, 20, fill=INK, rotate=-32)
    ink.stadium(388, 478, 13, 16, fill=INK, rotate=-44)
    ink.stadium(468, 474, 15, 22, fill=INK, rotate=58)
    motion_arcs(ink, 478, 372, r=16, n=2, sw=5, span=38, start=-28)


def face_thinking_bubble(ink):
    """Idea: glance-up ovals (one taller), puckered o, thought bubble with a bulb."""
    # face sits left so the thought bubble has a clear corner
    fx = 310
    ink.ellipse(fx - EYE_DX + 8, EYE_Y - 20, 50, 76, fill=INK)
    ink.ellipse(fx + EYE_DX + 6, EYE_Y - 4, 54, 40, fill=INK)
    ink.ellipse(fx + 36, MOUTH_Y + 2, 24, 28, fill=INK)
    ink.circle(530, 232, 12, fill=SEAFOAM, stroke=INK, sw=7)
    ink.circle(582, 176, 20, fill=SEAFOAM, stroke=INK, sw=8)
    bx, by = 698, 114
    ink.ellipse(bx, by, 96, 88, fill=SEAFOAM, stroke=INK, sw=10)
    lightbulb(ink, bx, by - 6, r=34)


def face_thinking_scratch(ink):
    """Working it out: asymmetric glance, side o, scratch-hand with motion lines."""
    ink.ellipse(CX - EYE_DX + 4, EYE_Y - 16, 50, 76, fill=INK)
    ink.ellipse(CX + EYE_DX + 8, EYE_Y + 6, 58, 26, fill=INK)
    ink.ellipse(CX + 28, MOUTH_Y + 4, 22, 26, fill=INK)
    # scratch just beside the squint, fingers almost at the temple
    ink.line(820, 260, 690, 210, INK, 36)
    ink.ellipse(648, 196, 42, 38, fill=INK)
    ink.stadium(612, 156, 14, 28, fill=INK, rotate=-42)
    ink.stadium(638, 144, 14, 30, fill=INK, rotate=-20)
    ink.stadium(666, 150, 13, 26, fill=INK, rotate=6)
    ink.stadium(684, 216, 14, 22, fill=INK, rotate=54)
    motion_arcs(ink, 598, 112, r=20, n=3, sw=6, span=50, start=-155)


FACES = {
    "sleepy-yawn": face_sleepy_yawn,
    "sleepy-cap": face_sleepy_cap,
    "sleepy-bubble": face_sleepy_bubble,
    "thinking-ponder": face_thinking_ponder,
    "thinking-bubble": face_thinking_bubble,
    "thinking-scratch": face_thinking_scratch,
}


def render(name, png_path, svg_path):
    ink = Ink(bg=SEAFOAM, scale=4)
    FACES[name](ink)
    return ink.finish(png_path, svg_path)


def framed_thumb(face, tw, th, bezel=12, radius=26):
    inner_w, inner_h = tw - bezel * 2, th - bezel * 2
    face_resized = face.convert("RGBA").resize((inner_w, inner_h), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    d = ImageDraw.Draw(canvas, "RGBA")
    d.rounded_rectangle([0, 0, tw - 1, th - 1], radius=radius, fill=rgb_bezel_dark())
    d.rounded_rectangle([1, 1, tw - 2, th - 2], radius=radius - 1, fill=rgb_bezel())
    d.rounded_rectangle(
        [bezel - 2, bezel - 2, tw - bezel + 1, th - bezel + 1],
        radius=max(4, radius - bezel + 2),
        fill=rgb_bezel_dark(),
    )
    mask = Image.new("L", (inner_w, inner_h), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        [0, 0, inner_w - 1, inner_h - 1], radius=max(3, radius - bezel), fill=255
    )
    canvas.paste(face_resized, (bezel, bezel), mask)
    return canvas


def rgb_bezel():
    from canvas import rgb
    return rgb(BEZEL) + (255,)


def rgb_bezel_dark():
    from canvas import rgb
    return rgb(BEZEL_DARK) + (255,)


def make_sheet(images):
    from canvas import rgb
    cols, rows = 3, 2
    thumb_w, thumb_h = 640, 384
    bezel, gap_x, gap_y = 12, 24, 78
    pad_x, pad_top, pad_bot = 48, 140, 56
    width = pad_x * 2 + cols * thumb_w + (cols - 1) * gap_x
    height = pad_top + rows * (thumb_h + gap_y) + pad_bot
    img = Image.new("RGB", (width, height), rgb(SHEET_BG))
    d = ImageDraw.Draw(img)
    title_f, sub_f, label_f = font(50, 600), font(22, 400), font(24, 600)
    title = "v3b  ·  Sleepy & Thinking"
    sub = "Same tall-oval language, more story  ·  800 × 480  ·  pick a favorite of each"
    tw, _ = text_size(d, title, title_f)
    d.text(((width - tw) / 2, 28), title, font=title_f, fill=rgb(SHEET_INK))
    sw, _ = text_size(d, sub, sub_f)
    d.text(((width - sw) / 2, 92), sub, font=sub_f, fill=rgb(SHEET_MUTED))
    for i, name in enumerate(VARIANTS):
        r, c = divmod(i, cols)
        x = pad_x + c * (thumb_w + gap_x)
        y = pad_top + r * (thumb_h + gap_y)
        thumb = framed_thumb(images[name], thumb_w, thumb_h, bezel=bezel, radius=28)
        img.paste(thumb, (x, y), thumb)
        lab = LABELS[name]
        lw, _ = text_size(d, lab, label_f)
        d.text((x + (thumb_w - lw) / 2, y + thumb_h + 16), lab, font=label_f, fill=rgb(SHEET_INK))
    path = ROOT / "sleepy-thinking-sheet.png"
    img.save(path, "PNG", optimize=True)
    return path


def make_zip():
    zpath = ROOT / "faces-v3b.zip"
    with zipfile.ZipFile(zpath, "w", compression=zipfile.ZIP_DEFLATED) as z:
        for p in sorted(ROOT.rglob("*")):
            if not p.is_file():
                continue
            if p.name == "faces-v3b.zip" or "__pycache__" in p.parts:
                continue
            if p.suffix.lower() in {".png", ".svg", ".py"}:
                z.write(p, p.relative_to(ROOT))
    return zpath


def main():
    svg_dir = ROOT / "svg"
    svg_dir.mkdir(parents=True, exist_ok=True)
    images = {}
    print("Rendering v3b sleepy / thinking variants…")
    for name in VARIANTS:
        png = ROOT / f"{name}.png"
        svg = svg_dir / f"{name}.svg"
        im = render(name, png, svg)
        images[name] = im
        print(f"  {png.name}  {im.size}")
    sheet = make_sheet(images)
    z = make_zip()
    print(f"  {sheet}  ({sheet.stat().st_size/1024:.0f} KB, {Image.open(sheet).size})")
    print(f"  {z}  ({z.stat().st_size/1024:.0f} KB)")


if __name__ == "__main__":
    main()
