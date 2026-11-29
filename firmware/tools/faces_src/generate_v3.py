#!/usr/bin/env python3
"""v3 — one style: tall solid-ink BMO ovals, big features, Ready Bull slim can."""
from __future__ import annotations

import sys
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from canvas import (  # noqa: E402
    BEZEL, BEZEL_DARK, CX, GEIST, INK, SEAFOAM, SHEET_BG, SHEET_INK, SHEET_MUTED, Ink, rgb,
)

EXPR_DIR = ROOT / "expressions"
FRAME_DIR = ROOT / "frames"
SVG_EXPR = ROOT / "svg" / "expressions"
SVG_FRAME = ROOT / "svg" / "frames"

from faces_v3_parts import (  # noqa: E402
    EYE_DX, EYE_Y, MOUTH_Y, draw_ready_bull_can, fierce_ovals, happy_arcs, mouth_flat, mouth_frown,
    mouth_open_d, mouth_smile, sleepy_pills, tall_ovals,
)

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



def draw_face(ink, expr, mouth_frame=None, face_cx=CX):
    """mouth_frame: None (use expr default), 'closed', 'mid', 'open'."""
    ink.background(SEAFOAM)
    ey, dx = EYE_Y, EYE_DX
    cy_m = MOUTH_Y

    # Drinking: shift the face left so the big can can sit up at the mouth
    if expr == "drinking":
        face_cx = 300
        # slightly tighter mouth, can takes the right side
        tall_ovals(ink, cx=face_cx, ey=ey, dx=dx)
        can_cx, can_cy, cw, ch, tilt = 618, 296, 178, 412, -24
        draw_ready_bull_can(
            ink, mouth_xy=(face_cx + 46, cy_m - 4),
            can_cx=can_cx, can_cy=can_cy, cw=cw, ch=ch, tilt=tilt,
        )
        return

    if expr == "happy":
        happy_arcs(ink, cx=face_cx, ey=ey, dx=dx)
        mouth_smile(ink, cx=face_cx, cy=cy_m, w=270, dip=50)
        return

    if expr == "fierce":
        fierce_ovals(ink, cx=face_cx, ey=ey, dx=dx)
        mouth_frown(ink, cx=face_cx, cy=cy_m, w=190, dip=12)
        return

    if expr == "sleepy":
        sleepy_pills(ink, cx=face_cx, ey=ey + 6, dx=dx)
        mouth_smile(ink, cx=face_cx, cy=cy_m, w=210, dip=22, thick=16)
        return

    if expr == "thinking":
        tall_ovals(ink, cx=face_cx, ey=ey, dx=dx, ox=28, oy=-24)
        mouth_flat(ink, cx=face_cx + 18, cy=cy_m, w=130)
        # glance dots, upper right
        for (x, y), r in (((636, 88), 11), ((678, 64), 16), ((726, 48), 21)):
            ink.circle(x, y, r, fill=INK)
        return

    # talking + mouth frames
    tall_ovals(ink, cx=face_cx, ey=ey, dx=dx)
    frame = mouth_frame or "open"
    if frame == "closed":
        mouth_smile(ink, cx=face_cx, cy=cy_m, w=220, dip=20, thick=16)
    elif frame == "mid":
        mouth_open_d(ink, cx=face_cx, cy=cy_m, w=200, h=70)
    else:
        mouth_open_d(ink, cx=face_cx, cy=cy_m, w=260, h=118)


def render(expr, png_path, svg_path, mouth_frame=None, scale=4):
    ink = Ink(bg=SEAFOAM, scale=scale)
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
    title = "Tall Oval Faces"
    sub = "BMO-like solid ink ovals  ·  800 × 480  ·  seafoam screen, no cheeks"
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
    path = ROOT / "expressions-v3-sheet.png"
    img.save(path, "PNG", optimize=True)
    return path


def make_closeup(ink: Ink):
    """Large close-up of the drinking face, zoomed on the eyes + can."""
    # internal buffer is 800*4 x 480*4 = 3200 x 1920
    hi = ink.im  # already 4x
    # crop a window around the face and can (layout coords)
    # eyes around x=180-420, y=80-280; can around x=480-800, y=40-480
    # window: (140, 40) to (800, 470) in layout space
    x0, y0, x1, y1 = 130, 20, 800, 475
    s = ink.s
    crop = hi.crop((int(x0 * s), int(y0 * s), int(x1 * s), int(y1 * s)))
    # output around 2000 px wide
    out_w = 2000
    out_h = int(out_w * crop.size[1] / crop.size[0])
    out = crop.resize((out_w, out_h), Image.Resampling.LANCZOS)
    path = ROOT / "drinking-closeup.png"
    out.save(path, "PNG", optimize=True)
    return path


def make_zip():
    zpath = ROOT / "faces-v3.zip"
    with zipfile.ZipFile(zpath, "w", compression=zipfile.ZIP_DEFLATED) as z:
        for p in sorted(ROOT.rglob("*")):
            if p.is_file() and p.name != "faces-v3.zip" and p.suffix.lower() in {".png", ".svg", ".py"}:
                if "__pycache__" in p.parts:
                    continue
                z.write(p, p.relative_to(ROOT))
    return zpath


def main():
    for p in (EXPR_DIR, FRAME_DIR, SVG_EXPR, SVG_FRAME):
        p.mkdir(parents=True, exist_ok=True)
    images = {}
    drink_ink = None
    print("Rendering v3 expressions…")
    for ename in EXPRESSIONS:
        png = EXPR_DIR / f"{ename}.png"
        svg = SVG_EXPR / f"{ename}.svg"
        im, ink = render(ename, png, svg)
        images[ename] = im
        print(f"  {png.name}  {im.size}")
        if ename == "drinking":
            drink_ink = ink
    print("Talking mouth frames…")
    for key, label in (("closed", "closed"), ("mid", "mid"), ("open", "open")):
        png = FRAME_DIR / f"talking-{label}.png"
        svg = SVG_FRAME / f"talking-{label}.svg"
        im, _ = render("talking", png, svg, mouth_frame=key)
        print(f"  {png.name}")
    print("Sheet + close-up…")
    sheet = make_sheet(images)
    close = make_closeup(drink_ink)
    z = make_zip()
    print(f"  {sheet}  ({sheet.stat().st_size/1024:.0f} KB, {Image.open(sheet).size})")
    print(f"  {close}  ({close.stat().st_size/1024:.0f} KB, {Image.open(close).size})")
    print(f"  {z}  ({z.stat().st_size/1024:.0f} KB)")


if __name__ == "__main__":
    main()
