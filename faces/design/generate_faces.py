#!/usr/bin/env python3
"""Render desk-robot face concepts, expression strips, contact sheets, and a zip."""
from __future__ import annotations

import sys
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

# Allow running from any cwd
ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from ink import (  # noqa: E402
    BEZEL, BEZEL_DARK, GEIST, SCALE, SHEET_BG, SHEET_INK, SHEET_MUTED, TEAL_BG, rgb, Ink,
)
from features import EXPRESSIONS, NEUTRAL  # noqa: E402
from styles import EXPRESSION_STYLES, STYLES  # noqa: E402

STYLES_DIR = ROOT / "styles"
EXPR_DIR = ROOT / "expressions"
SVG_STYLES = ROOT / "svg" / "styles"
SVG_EXPR = ROOT / "svg" / "expressions"


def font(size, weight=400):
    f = ImageFont.truetype(GEIST, size)
    f.set_variation_by_axes([weight])
    return f


def text_size(draw, text, fnt):
    b = draw.textbbox((0, 0), text, font=fnt)
    return b[2] - b[0], b[3] - b[1]


def render_face(style_key, state, png_path: Path, svg_path: Path):
    meta = {s[0]: s for s in STYLES}[style_key]
    crisp = style_key == "pixel"
    ink = Ink(bg=TEAL_BG, scale=SCALE, crisp=crisp)
    meta[3](ink, state)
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


def make_concepts_sheet(style_images):
    cols, rows = 4, 3
    thumb_w, thumb_h = 480, 288
    bezel = 11
    gap_x, gap_y = 32, 58
    pad_x, pad_top, pad_bot = 56, 132, 48
    width = pad_x * 2 + cols * thumb_w + (cols - 1) * gap_x
    height = pad_top + rows * (thumb_h + gap_y) + pad_bot
    img = Image.new("RGB", (width, height), rgb(SHEET_BG))
    d = ImageDraw.Draw(img)
    title_f, sub_f, label_f = font(54, 600), font(20, 400), font(22, 500)
    title = "Desk Robot Faces"
    sub = "800 × 480 landscape  ·  Waveshare 4-DSI-TOUCH-A  ·  white + bronze BMO housing"
    tw, _ = text_size(d, title, title_f)
    d.text(((width - tw) / 2, 36), title, font=title_f, fill=rgb(SHEET_INK))
    sw, _ = text_size(d, sub, sub_f)
    d.text(((width - sw) / 2, 98), sub, font=sub_f, fill=rgb(SHEET_MUTED))
    for i, (key, name, _desc, _fn) in enumerate(STYLES):
        row, col = i // cols, i % cols
        x = pad_x + col * (thumb_w + gap_x)
        y = pad_top + row * (thumb_h + gap_y)
        thumb = framed_thumb(style_images[key], thumb_w, thumb_h, bezel=bezel, radius=24)
        img.paste(thumb, (x, y), thumb)
        label = f"{i+1:02d}    {name}"
        lw, _ = text_size(d, label, label_f)
        d.text((x + (thumb_w - lw) / 2, y + thumb_h + 12), label, font=label_f, fill=rgb(SHEET_INK))
    path = ROOT / "face-concepts-sheet.png"
    img.save(path, "PNG", optimize=True)
    return path, img


def make_expressions_sheet(expr_images):
    expr_names = list(EXPRESSIONS.keys())
    style_titles = {s[0]: s[1] for s in STYLES}
    cols, rows = 6, 3
    thumb_w, thumb_h = 360, 216
    bezel, gap_x, gap_y = 8, 18, 54
    left = 168
    pad_x, pad_top, pad_bot = 40, 124, 44
    width = pad_x + left + cols * thumb_w + (cols - 1) * gap_x + pad_x
    height = pad_top + rows * (thumb_h + gap_y) + pad_bot
    img = Image.new("RGB", (width, height), rgb(SHEET_BG))
    d = ImageDraw.Draw(img)
    title_f, sub_f, label_f, side_f = font(48, 600), font(20, 400), font(17, 500), font(20, 600)
    title = "Expressions"
    sub = "Pills, Fierce Brows, and Bronze Rings  ·  happy, fierce, sleepy, talking, drinking, thinking"
    tw, _ = text_size(d, title, title_f)
    d.text(((width - tw) / 2, 32), title, font=title_f, fill=rgb(SHEET_INK))
    sw, _ = text_size(d, sub, sub_f)
    d.text(((width - sw) / 2, 88), sub, font=sub_f, fill=rgb(SHEET_MUTED))
    labels = {
        "happy": "Happy", "fierce": "Fierce", "sleepy": "Sleepy",
        "talking": "Talking", "drinking": "Drinking", "thinking": "Thinking",
    }
    for r, key in enumerate(EXPRESSION_STYLES):
        y = pad_top + r * (thumb_h + gap_y)
        name = style_titles[key]
        nw, nh = text_size(d, name, side_f)
        d.text((pad_x + (left - 16 - nw), y + (thumb_h - nh) / 2), name, font=side_f, fill=rgb(SHEET_INK))
        for c, ename in enumerate(expr_names):
            x = pad_x + left + c * (thumb_w + gap_x)
            thumb = framed_thumb(expr_images[(key, ename)], thumb_w, thumb_h, bezel=bezel, radius=18)
            img.paste(thumb, (x, y), thumb)
            lab = labels[ename]
            lw, _ = text_size(d, lab, label_f)
            d.text((x + (thumb_w - lw) / 2, y + thumb_h + 10), lab, font=label_f, fill=rgb(SHEET_MUTED))
    path = ROOT / "expressions-sheet.png"
    img.save(path, "PNG", optimize=True)
    return path, img


def make_zip():
    zpath = ROOT / "faces.zip"
    with zipfile.ZipFile(zpath, "w", compression=zipfile.ZIP_DEFLATED) as z:
        for p in sorted(ROOT.rglob("*")):
            if p.is_file() and p.name != "faces.zip" and p.suffix.lower() in {".png", ".svg", ".py", ".md"}:
                z.write(p, p.relative_to(ROOT))
    return zpath


def main():
    for p in (STYLES_DIR, EXPR_DIR, SVG_STYLES, SVG_EXPR):
        p.mkdir(parents=True, exist_ok=True)
    style_images = {}
    print("Rendering style concepts…")
    for i, (key, name, desc, _fn) in enumerate(STYLES, 1):
        png = STYLES_DIR / f"{i:02d}-{key}.png"
        svg = SVG_STYLES / f"{i:02d}-{key}.svg"
        im = render_face(key, NEUTRAL, png, svg)
        style_images[key] = im
        print(f"  {png.name}")
    keep = {f"{k}-{e}.png" for k in EXPRESSION_STYLES for e in EXPRESSIONS}
    keep_svg = {f"{k}-{e}.svg" for k in EXPRESSION_STYLES for e in EXPRESSIONS}
    for folder, allowed in ((EXPR_DIR, keep), (SVG_EXPR, keep_svg)):
        for oldp in folder.glob("*"):
            if oldp.is_file() and oldp.name not in allowed:
                oldp.unlink()
    expr_images = {}
    print("Rendering expression strips…")
    for key in EXPRESSION_STYLES:
        for ename, st in EXPRESSIONS.items():
            png = EXPR_DIR / f"{key}-{ename}.png"
            svg = SVG_EXPR / f"{key}-{ename}.svg"
            im = render_face(key, st, png, svg)
            expr_images[(key, ename)] = im
            print(f"  {png.name}")
    print("Composing sheets…")
    p1, _ = make_concepts_sheet(style_images)
    p2, _ = make_expressions_sheet(expr_images)
    z = make_zip()
    print(f"  {p1}  ({p1.stat().st_size/1024:.0f} KB, {Image.open(p1).size})")
    print(f"  {p2}  ({p2.stat().st_size/1024:.0f} KB, {Image.open(p2).size})")
    print(f"  {z}  ({z.stat().st_size/1024:.0f} KB)")


if __name__ == "__main__":
    main()
