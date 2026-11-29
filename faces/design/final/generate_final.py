#!/usr/bin/env python3
"""Final face set — v3 happy/fierce/talking/drinking, v3b chin-tap thinking, new closed-eye sleepy."""
from __future__ import annotations

import math
import sys
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
V3 = ROOT.parent / "v3"
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(V3))

from canvas import (  # noqa: E402
    BEZEL, BEZEL_DARK, CX, CY, GEIST, H, INK, SEAFOAM, SHEET_BG, SHEET_INK,
    SHEET_MUTED, W, Ink, cubic, rgb, rot_pt,
)
import generate_v3 as v3  # noqa: E402

EXPR_DIR = ROOT / "expressions"
FRAME_DIR = ROOT / "frames"
SVG_EXPR = ROOT / "svg" / "expressions"
SVG_FRAME = ROOT / "svg" / "frames"

EYE_Y = v3.EYE_Y          # 198
EYE_DX = v3.EYE_DX        # 118
OVAL_RX, OVAL_RY = v3.OVAL_RX, v3.OVAL_RY
MOUTH_Y = v3.MOUTH_Y      # 360
STROKE = v3.STROKE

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
# Sleepy — fully closed lids + growing Z trail
# ---------------------------------------------------------------------------

def closed_lid(ink, ex, ey, hw=70, dip=44, thick=22):
    """Thick downward-curved closed lid, same width scale as the tall ovals."""
    pts = cubic(
        (ex - hw, ey - 10),
        (ex - hw * 0.28, ey + dip),
        (ex + hw * 0.28, ey + dip),
        (ex + hw, ey - 10),
        28,
    )
    ink.polyline(pts, INK, thick)


def letter_z(ink, x, y, size, rot=18, thick=None):
    """Blocky cartoon Z as three thick strokes, rotated around its center."""
    if thick is None:
        thick = max(7, size * 0.22)
    hw, hh = size * 0.48, size * 0.52
    raw = [
        (x - hw, y - hh),
        (x + hw, y - hh),
        (x - hw, y + hh),
        (x + hw, y + hh),
    ]
    pts = [rot_pt(px, py, x, y, rot) for px, py in raw]
    ink.polyline(pts, INK, thick)


def motion_arcs(ink, cx, cy, r=36, n=3, sw=6, span=50, start=-80):
    """Short tap motion lines (chin-tap thinking, kept as-is)."""
    for i in range(n):
        rr = r + i * 14
        a0 = math.radians(start + i * 8)
        a1 = math.radians(start + span + i * 6)
        pts = []
        steps = 10
        for k in range(steps + 1):
            a = a0 + (a1 - a0) * k / steps
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
        ink.polyline(pts, INK, max(3, sw - i))


def face_sleepy(ink):
    """Fully closed lids, small relaxed smile, growing Z z Z z z, slight nod."""
    with ink.transformed(rotate_cw=6, origin=(CX, CY + 16)):
        # same stations as the tall ovals; right lid a little lower for charm
        closed_lid(ink, CX - EYE_DX, EYE_Y + 2, hw=70, dip=42, thick=22)
        closed_lid(ink, CX + EYE_DX, EYE_Y + 16, hw=70, dip=46, thick=22)
        # small soft smile — relaxed, not a big happy grin
        v3.mouth_smile(ink, cx=CX + 4, cy=MOUTH_Y - 6, w=150, dip=18, thick=16)
    # trail of growing Z's, world space, rising up-right — all kept on-canvas
    trail = (
        (625, 170, 24, 12, 7),
        (665, 134, 34, 16, 8),
        (706, 98, 44, 20, 10),
        (748, 58, 52, 24, 12),
    )
    for x, y, size, rot, thick in trail:
        letter_z(ink, x, y, size, rot=rot, thick=thick)


def face_thinking(ink):
    """v3b Chin tap — kept as-is."""
    ink.ellipse(CX - EYE_DX + 16, EYE_Y - 22, 50, 76, fill=INK)
    ink.ellipse(CX + EYE_DX + 24, EYE_Y - 6, 58, 28, fill=INK)
    ink.ellipse(CX + 22, 322, 24, 28, fill=INK)
    ink.line(480, 530, 450, 500, INK, 36)
    ink.ellipse(428, 478, 42, 46, fill=INK)
    ink.stadium(440, 418, 16, 38, fill=INK, rotate=10)
    ink.stadium(400, 462, 14, 20, fill=INK, rotate=-32)
    ink.stadium(388, 478, 13, 16, fill=INK, rotate=-44)
    ink.stadium(468, 474, 15, 22, fill=INK, rotate=58)
    motion_arcs(ink, 478, 372, r=16, n=2, sw=5, span=38, start=-28)


def draw_face(ink, expr, mouth_frame=None):
    if expr == "sleepy":
        face_sleepy(ink)
        return
    if expr == "thinking":
        face_thinking(ink)
        return
    v3.draw_face(ink, expr, mouth_frame=mouth_frame)


def render(expr, png_path, svg_path, mouth_frame=None):
    ink = Ink(bg=SEAFOAM, scale=4)
    draw_face(ink, expr, mouth_frame=mouth_frame)
    return ink.finish(png_path, svg_path), ink


def framed_thumb(face, tw, th, bezel=12, radius=26):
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
    cols, rows = 3, 2
    thumb_w, thumb_h = 640, 384
    bezel, gap_x, gap_y = 12, 24, 64
    pad_x, pad_top, pad_bot = 48, 130, 48
    width = pad_x * 2 + cols * thumb_w + (cols - 1) * gap_x
    height = pad_top + rows * (thumb_h + gap_y) + pad_bot
    img = Image.new("RGB", (width, height), rgb(SHEET_BG))
    d = ImageDraw.Draw(img)
    title_f, sub_f, label_f = font(54, 600), font(22, 400), font(26, 600)
    title = "Final Faces"
    sub = "Tall-oval style  ·  800 × 480  ·  seafoam + ink, no cheeks"
    tw, _ = text_size(d, title, title_f)
    d.text(((width - tw) / 2, 28), title, font=title_f, fill=rgb(SHEET_INK))
    sw, _ = text_size(d, sub, sub_f)
    d.text(((width - sw) / 2, 90), sub, font=sub_f, fill=rgb(SHEET_MUTED))
    for i, ename in enumerate(EXPRESSIONS):
        r, c = divmod(i, cols)
        x = pad_x + c * (thumb_w + gap_x)
        y = pad_top + r * (thumb_h + gap_y)
        thumb = framed_thumb(images[ename], thumb_w, thumb_h, bezel=bezel, radius=28)
        img.paste(thumb, (x, y), thumb)
        lab = LABELS[ename]
        lw, _ = text_size(d, lab, label_f)
        d.text((x + (thumb_w - lw) / 2, y + thumb_h + 14), lab, font=label_f, fill=rgb(SHEET_INK))
    path = ROOT / "final-faces-sheet.png"
    img.save(path, "PNG", optimize=True)
    return path


def make_zip():
    zpath = ROOT / "faces-final.zip"
    with zipfile.ZipFile(zpath, "w", compression=zipfile.ZIP_DEFLATED) as z:
        for p in sorted(ROOT.rglob("*")):
            if not p.is_file():
                continue
            if p.name == "faces-final.zip" or "__pycache__" in p.parts:
                continue
            if p.suffix.lower() in {".png", ".svg", ".py"}:
                z.write(p, p.relative_to(ROOT))
    return zpath


def main():
    for p in (EXPR_DIR, FRAME_DIR, SVG_EXPR, SVG_FRAME):
        p.mkdir(parents=True, exist_ok=True)
    images = {}
    print("Rendering final expressions…")
    for ename in EXPRESSIONS:
        png = EXPR_DIR / f"{ename}.png"
        svg = SVG_EXPR / f"{ename}.svg"
        im, _ = render(ename, png, svg)
        images[ename] = im
        print(f"  {png.name}  {im.size}")
    print("Talking mouth frames…")
    for label in ("closed", "mid", "open"):
        png = FRAME_DIR / f"talking-{label}.png"
        svg = SVG_FRAME / f"talking-{label}.svg"
        im, _ = render("talking", png, svg, mouth_frame=label)
        print(f"  {png.name}")
    sheet = make_sheet(images)
    z = make_zip()
    print(f"  {sheet}  ({sheet.stat().st_size/1024:.0f} KB, {Image.open(sheet).size})")
    print(f"  {z}  ({z.stat().st_size/1024:.0f} KB)")


if __name__ == "__main__":
    main()
