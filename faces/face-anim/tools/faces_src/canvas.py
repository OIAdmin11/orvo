#!/usr/bin/env python3
"""Flat, antialiased 800x480 drawing (PNG + SVG). No glows, vignettes, or gradients."""
from __future__ import annotations

import math
from contextlib import contextmanager
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

W, H = 800, 480
CX, CY = 400, 240
EYE_Y = 208
EYE_DX = 80
MOUTH_Y = 312
SCALE = 4

# BMO-like pale seafoam and dark ink
SEAFOAM = "#8FCFB8"
INK = "#1A221F"
SHEET_BG = "#EFE8DC"
SHEET_INK = "#2C2118"
SHEET_MUTED = "#7A6A58"
BEZEL = "#A07850"
BEZEL_DARK = "#7A5A38"
GEIST = "/usr/share/fonts/truetype/sand-box/google/Geist/Geist-VariableFont_wght.ttf"


def rgb(c):
    if c is None:
        return None
    if isinstance(c, tuple):
        return c
    s = c.lstrip("#")
    return (int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16))


def lerp(a, b, t):
    return a + (b - a) * t


def rot_pt(x, y, cx, cy, deg):
    a = math.radians(deg)
    ca, sa = math.cos(a), math.sin(a)
    dx, dy = x - cx, y - cy
    return (cx + dx * ca - dy * sa, cy + dx * sa + dy * ca)


def cubic(p0, p1, p2, p3, n=40):
    pts = []
    for i in range(n + 1):
        t = i / n
        u = 1 - t
        x = u*u*u*p0[0] + 3*u*u*t*p1[0] + 3*u*t*t*p2[0] + t*t*t*p3[0]
        y = u*u*u*p0[1] + 3*u*u*t*p1[1] + 3*u*t*t*p2[1] + t*t*t*p3[1]
        pts.append((x, y))
    return pts


def path_d(pts, close=True):
    if not pts:
        return ""
    d = "M {:.2f} {:.2f}".format(pts[0][0], pts[0][1])
    for x, y in pts[1:]:
        d += " L {:.2f} {:.2f}".format(x, y)
    if close:
        d += " Z"
    return d


def stadium_pts(cx, cy, rx, ry, rotate=0, n=20):
    r = min(rx, ry)
    raw = []
    corners = [
        (cx + rx - r, cy - ry + r, -90, 0),
        (cx + rx - r, cy + ry - r, 0, 90),
        (cx - rx + r, cy + ry - r, 90, 180),
        (cx - rx + r, cy - ry + r, 180, 270),
    ]
    for ox, oy, a0, a1 in corners:
        for i in range(n + 1):
            a = math.radians(a0 + (a1 - a0) * i / n)
            raw.append((ox + r * math.cos(a), oy + r * math.sin(a)))
    if rotate:
        raw = [rot_pt(x, y, cx, cy, rotate) for x, y in raw]
    return raw


class Ink:
    def __init__(self, bg=SEAFOAM, scale=SCALE, crisp=False):
        self.bg = bg
        self.s = 1 if crisp else scale
        self.crisp = crisp
        self.im = Image.new("RGBA", (W * self.s, H * self.s), rgb(bg) + (255,))
        self.draw = ImageDraw.Draw(self.im, "RGBA")
        self.svg_defs = []
        self.svg_body = []
        self._opacity = 1.0

    def _bbox(self, x0, y0, x1, y1):
        s = self.s
        return [x0 * s, y0 * s, x1 * s, y1 * s]

    def _box(self, x, y, w, h):
        s = self.s
        return [x * s, y * s, (x + w) * s, (y + h) * s]

    def _pts(self, pts):
        s = self.s
        return [(x * s, y * s) for x, y in pts]

    def _col(self, c, opacity=None):
        if c is None:
            return None
        t = rgb(c)
        op = self._opacity if opacity is None else opacity * self._opacity
        return t + (int(round(255 * op)),)

    def _svg_col(self, c, opacity=None):
        if c is None:
            return "none"
        op = self._opacity if opacity is None else opacity * self._opacity
        t = rgb(c)
        if op >= 0.999:
            return "#%02X%02X%02X" % t
        return "rgba(%d,%d,%d,%.4f)" % (t[0], t[1], t[2], op)

    def _emit(self, s):
        self.svg_body.append(s)

    def background(self, color=None):
        self.rect(0, 0, W, H, r=0, fill=color or self.bg)

    def rect(self, x, y, w, h, r=0, fill=None, stroke=None, sw=0, opacity=None):
        fill_c = self._col(fill, opacity)
        stroke_c = self._col(stroke, opacity)
        width = max(1, int(sw * self.s)) if sw else 0
        box = self._box(x, y, w, h)
        if r > 0:
            self.draw.rounded_rectangle(box, radius=r * self.s, fill=fill_c, outline=stroke_c if sw else None, width=width)
        else:
            self.draw.rectangle(box, fill=fill_c, outline=stroke_c if sw else None, width=width)
        attrs = f'x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}"'
        if r:
            attrs += f' rx="{r:.2f}" ry="{r:.2f}"'
        attrs += f' fill="{self._svg_col(fill, opacity)}" stroke="{self._svg_col(stroke, opacity)}"'
        attrs += f' stroke-width="{sw:.2f}"' if sw else ' stroke-width="0"'
        self._emit(f"<rect {attrs}/>")

    def ellipse(self, cx, cy, rx, ry, fill=None, stroke=None, sw=0, opacity=None):
        fill_c = self._col(fill, opacity)
        stroke_c = self._col(stroke, opacity)
        width = max(1, int(sw * self.s)) if sw else 0
        self.draw.ellipse(self._bbox(cx - rx, cy - ry, cx + rx, cy + ry), fill=fill_c, outline=stroke_c if sw else None, width=width)
        attrs = f'cx="{cx:.2f}" cy="{cy:.2f}" rx="{rx:.2f}" ry="{ry:.2f}"'
        attrs += f' fill="{self._svg_col(fill, opacity)}" stroke="{self._svg_col(stroke, opacity)}"'
        attrs += f' stroke-width="{sw:.2f}"' if sw else ' stroke-width="0"'
        self._emit(f"<ellipse {attrs}/>")

    def circle(self, cx, cy, r, fill=None, stroke=None, sw=0, opacity=None):
        self.ellipse(cx, cy, r, r, fill, stroke, sw, opacity)

    def polygon(self, pts, fill=None, stroke=None, sw=0, opacity=None, join="round"):
        fill_c = self._col(fill, opacity)
        stroke_c = self._col(stroke, opacity)
        p = self._pts(pts)
        self.draw.polygon(p, fill=fill_c, outline=stroke_c if sw else None)
        if sw and stroke_c:
            self.draw.line(p + [p[0]], fill=stroke_c, width=max(1, int(sw * self.s)), joint=join)
        d = path_d(pts, close=True)
        self._emit(
            f'<path d="{d}" fill="{self._svg_col(fill, opacity)}" stroke="{self._svg_col(stroke, opacity)}" '
            f'stroke-width="{sw:.2f}" stroke-linejoin="{join}" stroke-linecap="round"/>'
        )

    def polyline(self, pts, stroke, sw, cap="round", join="round", opacity=None, close=False):
        if len(pts) < 2:
            return
        stroke_c = self._col(stroke, opacity)
        p = self._pts(pts)
        if close:
            p = p + [p[0]]
        width = max(1, int(round(sw * self.s)))
        self.draw.line(p, fill=stroke_c, width=width, joint="curve" if join == "round" else None)
        if cap == "round" and stroke_c:
            r = width / 2
            for x, y in (p[0], p[-1]):
                self.draw.ellipse([x - r, y - r, x + r, y + r], fill=stroke_c)
        d = path_d(pts, close=close)
        self._emit(
            f'<path d="{d}" fill="none" stroke="{self._svg_col(stroke, opacity)}" stroke-width="{sw:.2f}" '
            f'stroke-linecap="{cap}" stroke-linejoin="{join}"/>'
        )

    def line(self, x1, y1, x2, y2, stroke, sw, cap="round", opacity=None):
        self.polyline([(x1, y1), (x2, y2)], stroke, sw, cap=cap, opacity=opacity)

    def stadium(self, cx, cy, rx, ry, fill=None, stroke=None, sw=0, rotate=0, opacity=None):
        if abs(rotate) < 0.01:
            self.rect(cx - rx, cy - ry, rx * 2, ry * 2, r=min(rx, ry), fill=fill, stroke=stroke, sw=sw, opacity=opacity)
            return
        self.polygon(stadium_pts(cx, cy, rx, ry, rotate), fill=fill, stroke=stroke, sw=sw, opacity=opacity)

    def clip_draw(self, pts, drawer):
        """Draw `drawer()` clipped to a polygon (layout coords)."""
        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        old_im, old_draw, old_body = self.im, self.draw, self.svg_body
        self.im = layer
        self.draw = ImageDraw.Draw(layer, "RGBA")
        clip_id = f"clip{len(self.svg_defs)+1}"
        inner = []
        self.svg_body = inner
        drawer()
        mask = Image.new("L", layer.size, 0)
        ImageDraw.Draw(mask).polygon(self._pts(pts), fill=255)
        if not self.crisp and self.s >= 2:
            mask = mask.filter(ImageFilter.GaussianBlur(radius=0.6))
        layer.putalpha(ImageChops.multiply(layer.split()[3], mask))
        old_im.alpha_composite(layer)
        self.im, self.draw = old_im, ImageDraw.Draw(old_im, "RGBA")
        self.svg_body = old_body
        self.svg_defs.append(f'<clipPath id="{clip_id}"><path d="{path_d(pts, True)}"/></clipPath>')
        self._emit(f'<g clip-path="url(#{clip_id})">')
        self.svg_body.extend(inner)
        self._emit("</g>")

    @contextmanager
    def transformed(self, rotate_cw=0, origin=(0, 0)):

        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        old_im, old_body = self.im, self.svg_body
        self.im = layer
        self.draw = ImageDraw.Draw(layer, "RGBA")
        inner = []
        self.svg_body = inner
        try:
            yield
        finally:
            ox, oy = origin[0] * self.s, origin[1] * self.s
            if abs(rotate_cw) > 0.01:
                layer = layer.rotate(-rotate_cw, center=(ox, oy), resample=Image.Resampling.BICUBIC, expand=False)
            old_im.alpha_composite(layer)
            self.im = old_im
            self.draw = ImageDraw.Draw(old_im, "RGBA")
            self.svg_body = old_body
            self._emit(f'<g transform="rotate({rotate_cw:.2f} {origin[0]:.2f} {origin[1]:.2f})">')
            self.svg_body.extend(inner)
            self._emit("</g>")

    def text(self, x, y, s, size=16, fill="#FFFFFF", weight=700, anchor="mm", opacity=None):
        f = ImageFont.truetype(GEIST, max(1, int(round(size * self.s))))
        f.set_variation_by_axes([weight])
        self.draw.text((x * self.s, y * self.s), s, font=f, fill=self._col(fill, opacity), anchor=anchor)
        xml = s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        ta = "middle" if anchor[0] == "m" else ("end" if anchor[0] == "r" else "start")
        db = "middle" if len(anchor) > 1 and anchor[1] == "m" else "alphabetic"
        self._emit(
            f'<text x="{x:.2f}" y="{y:.2f}" font-family="Geist, Helvetica, sans-serif" '
            f'font-size="{size:.1f}" font-weight="{weight}" fill="{self._svg_col(fill, opacity)}" '
            f'text-anchor="{ta}" dominant-baseline="{db}">{xml}</text>'
        )

    def finish(self, png_path: Path, svg_path: Path):
        if self.crisp:
            out = self.im.convert("RGBA")
        else:
            out = self.im.resize((W, H), Image.Resampling.LANCZOS)
        png_path.parent.mkdir(parents=True, exist_ok=True)
        out.save(png_path, "PNG", optimize=True)
        svg_path.parent.mkdir(parents=True, exist_ok=True)
        body = "\n    ".join(self.svg_body)
        defs = "\n    ".join(self.svg_defs)
        defs_block = f"  <defs>\n    {defs}\n  </defs>\n" if self.svg_defs else ""
        svg_path.write_text(
            f'<?xml version="1.0" encoding="UTF-8"?>\n'
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
            f'viewBox="0 0 {W} {H}" shape-rendering="{"crispEdges" if self.crisp else "geometricPrecision"}">\n'
            f"{defs_block}"
            f"  {body}\n"
            f"</svg>\n"
        )
        return out

    def raster(self, out_w=W, out_h=H):
        if self.crisp and (out_w, out_h) == (W, H):
            return self.im.convert("RGBA")
        return self.im.resize((out_w, out_h), Image.Resampling.LANCZOS)
