#!/usr/bin/env python3
"""Supersampled PNG + SVG drawing context for 800x480 robot faces."""
from __future__ import annotations

import math
from contextlib import contextmanager
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

W, H = 800, 480
CX, CY = 400, 240
EYE_Y = 200
EYE_DX = 154
MOUTH_Y = 352
SCALE = 4

INK = "#0B0D0E"
CREAM = "#F4EFE4"
CREAM_DIM = "#C9C0AE"
BRONZE = "#C4894A"
BRONZE_DEEP = "#8A5A2B"
BRONZE_LIGHT = "#E0B07A"
MINT = "#7EC8B8"
TEAL_BG = "#0E2428"
TEAL_BG_WARM = "#121918"
TEAL_MID = "#1A353A"
LID = "#163036"
AMBER = "#E8B058"
BLUSH = "#C9786A"
WHITE = "#FFFFFF"
BMO_BG = "#5FA894"
BMO_INK = "#1C2A28"
PIXEL_BG = "#0C140F"
PIXEL_ON = "#D9C9A8"
PIXEL_OFF = "#1A2A22"
MATRIX_ON = "#E0B07A"
MATRIX_OFF = "#1A2A2C"
VISOR_BG = "#070D10"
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


def almond(cx, cy, rx, ry, rotate=0, point=0.52):
    k = rx * point
    left, right = (cx - rx, cy), (cx + rx, cy)
    pts = cubic(left, (left[0] + k, cy - ry), (right[0] - k, cy - ry), right, 36)
    pts += cubic(right, (right[0] - k, cy + ry), (left[0] + k, cy + ry), left, 36)[1:]
    if rotate:
        pts = [rot_pt(x, y, cx, cy, rotate) for x, y in pts]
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


def circle_pts(cx, cy, r, step=5):
    return [
        (cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)))
        for a in range(0, 360, step)
    ]


def half_width(dy, rx, ry, kind="stadium"):
    dy = abs(dy)
    if dy >= ry - 0.01:
        return 2.0
    if kind == "almond":
        return max(2.0, rx * math.sqrt(max(0.0, 1 - (dy / ry) ** 2)))
    r = min(rx, ry)
    return (rx - r) + math.sqrt(max(0.0, r * r - dy * dy))


def lid_edge_pts(cx, cy, rx, ry, y_lid, bulge, kind="stadium", n=28):
    hw = half_width(y_lid - cy, rx, ry, kind)
    pts = []
    for i in range(n + 1):
        t = i / n
        x = cx - hw + 2 * hw * t
        y = y_lid + bulge * math.sin(math.pi * t)
        pts.append((x, y))
    return pts


def _full_eye(cx, cy, rx, ry, kind):
    if kind == "stadium":
        return stadium_pts(cx, cy, rx, ry, 0)
    if kind == "circle":
        return circle_pts(cx, cy, rx, 4)
    return almond(cx, cy, rx, ry, 0)


def _contour_lr(pts, predicate, right_to_left=False):
    """Outline points matching predicate, sorted left-to-right (or reverse)."""
    sel = [p for p in pts if predicate(p)]
    sel = sorted(sel, key=lambda p: p[0], reverse=right_to_left)
    # drop near-duplicates
    out = []
    for p in sel:
        if not out or abs(p[0] - out[-1][0]) > 0.4 or abs(p[1] - out[-1][1]) > 0.4:
            out.append(p)
    return out


def clean_opening(cx, cy, rx, ry, lid_u, lid_l, rotate=0, kind="stadium", bulge=5):
    """Smooth visible-eye polygon. If a lid is barely closed, keep the real contour
    on that side so the opening never collapses to a triangle at the tip."""
    full = _full_eye(cx, cy, rx, ry, kind)
    if lid_u <= 0.02 and lid_l <= 0.02:
        pts = full
    else:
        y_top = cy - ry + (2 * ry) * lid_u
        y_bot = cy + ry - (2 * ry) * lid_l
        if y_bot < y_top + 8:
            mid = (y_top + y_bot) / 2
            y_top, y_bot = mid - 4, mid + 4
        if lid_u > 0.02:
            upper = lid_edge_pts(cx, cy, rx, ry, y_top, bulge, kind)
            y_u = y_top
        else:
            upper = _contour_lr(full, lambda p: p[1] <= cy + 0.8, right_to_left=False)
            y_u = cy
        if lid_l > 0.02:
            lower = lid_edge_pts(cx, cy, rx, ry, y_bot, -bulge * 0.7, kind)[::-1]
            y_d = y_bot
        else:
            lower = _contour_lr(full, lambda p: p[1] >= cy - 0.8, right_to_left=True)
            y_d = cy

        def side(y0, y1, sign, n=16):
            pts_s = []
            if abs(y1 - y0) < 1:
                return pts_s
            for i in range(n + 1):
                yy = lerp(y0, y1, i / n)
                hw = half_width(yy - cy, rx, ry, kind)
                pts_s.append((cx + sign * hw, yy))
            return pts_s

        # Include left/right silhouettes between the lids so squints stay capsule-shaped,
        # not trapezoids or hexagons.
        pts = upper + side(y_u, y_d, 1)[1:-1] + lower + side(y_d, y_u, -1)[1:-1]
    if rotate:
        pts = [rot_pt(x, y, cx, cy, rotate) for x, y in pts]
    return pts


def lid_clip(eye_pts, cx, cy, lid_u, lid_l, rx, rotate=0):
    # Back-compat wrapper; prefer clean_opening for new drawing.
    ys = [p[1] for p in eye_pts]
    ry = (max(ys) - min(ys)) / 2 if ys else 50
    return clean_opening(cx, cy, rx, ry, lid_u, lid_l, rotate, kind="almond")


class Ink:
    def __init__(self, bg=TEAL_BG, scale=SCALE, crisp=False):
        self.bg = bg
        self.s = 1 if crisp else scale
        self.crisp = crisp
        self.im = Image.new("RGBA", (W * self.s, H * self.s), rgb(bg) + (255,))
        self.draw = ImageDraw.Draw(self.im, "RGBA")
        self.svg_defs = []
        self.svg_body = []
        self._fid = 0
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

    def _new_id(self, prefix="f"):
        self._fid += 1
        return f"{prefix}{self._fid}"

    @contextmanager
    def opacity(self, op):
        prev = self._opacity
        self._opacity = prev * op
        self._emit(f'<g opacity="{self._opacity:.4f}">')
        try:
            yield
        finally:
            self._emit("</g>")
            self._opacity = prev

    def background(self, color=None):
        self.rect(0, 0, W, H, r=0, fill=color or self.bg)

    def rect(self, x, y, w, h, r=0, fill=None, stroke=None, sw=0, opacity=None):
        fill_c = self._col(fill, opacity)
        stroke_c = self._col(stroke, opacity)
        box = self._box(x, y, w, h)
        width = max(1, int(sw * self.s)) if sw else 0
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
        attrs = f'd="{d}" fill="{self._svg_col(fill, opacity)}" stroke="{self._svg_col(stroke, opacity)}"'
        attrs += f' stroke-width="{sw:.2f}" stroke-linejoin="{join}" stroke-linecap="round"'
        self._emit(f"<path {attrs}/>")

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
        attrs = f'd="{d}" fill="none" stroke="{self._svg_col(stroke, opacity)}" stroke-width="{sw:.2f}"'
        attrs += f' stroke-linecap="{cap}" stroke-linejoin="{join}"'
        self._emit(f"<path {attrs}/>")

    def line(self, x1, y1, x2, y2, stroke, sw, cap="round", opacity=None):
        self.polyline([(x1, y1), (x2, y2)], stroke, sw, cap=cap, opacity=opacity)

    def stadium(self, cx, cy, rx, ry, fill=None, stroke=None, sw=0, rotate=0, opacity=None):
        if abs(rotate) < 0.01:
            self.rect(cx - rx, cy - ry, rx * 2, ry * 2, r=min(rx, ry), fill=fill, stroke=stroke, sw=sw, opacity=opacity)
            return
        self.polygon(stadium_pts(cx, cy, rx, ry, rotate), fill=fill, stroke=stroke, sw=sw, opacity=opacity)

    def glow(self, cx, cy, rx, ry, color, blur=18, opacity=0.45):
        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer, "RGBA").ellipse(
            self._bbox(cx - rx, cy - ry, cx + rx, cy + ry), fill=self._col(color, opacity)
        )
        layer = layer.filter(ImageFilter.GaussianBlur(radius=max(1, blur * self.s / 4)))
        self.im.alpha_composite(layer)
        self.draw = ImageDraw.Draw(self.im, "RGBA")
        fid = self._new_id("glow")
        self.svg_defs.append(
            f'<filter id="{fid}" x="-80%" y="-80%" width="260%" height="260%">'
            f'<feGaussianBlur stdDeviation="{blur * 0.45:.2f}" result="b"/>'
            f'<feMerge><feMergeNode in="b"/><feMergeNode in="b"/></feMerge></filter>'
        )
        self._emit(
            f'<ellipse cx="{cx:.2f}" cy="{cy:.2f}" rx="{rx:.2f}" ry="{ry:.2f}" '
            f'fill="{self._svg_col(color, opacity)}" filter="url(#{fid})" stroke="none"/>'
        )

    def clip_draw(self, pts, drawer):
        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        old_im, old_draw, old_body = self.im, self.draw, self.svg_body
        self.im = layer
        self.draw = ImageDraw.Draw(layer, "RGBA")
        clip_id = self._new_id("clip")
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

    def vignette(self, strength=0.42, color="#000000"):
        mask = Image.new("L", self.im.size, 0)
        pad_x, pad_y = int(8 * self.s), int(-10 * self.s)
        ImageDraw.Draw(mask).ellipse([pad_x, pad_y, self.im.size[0] - pad_x, self.im.size[1] - pad_y], fill=255)
        mask = mask.filter(ImageFilter.GaussianBlur(radius=72 * self.s / 4))
        inv = ImageChops.invert(mask).point(lambda p: int(p * strength))
        overlay = Image.new("RGBA", self.im.size, rgb(color) + (255,))
        overlay.putalpha(inv)
        self.im.alpha_composite(overlay)
        self.draw = ImageDraw.Draw(self.im, "RGBA")
        fid = self._new_id("vig")
        self.svg_defs.append(
            f'<radialGradient id="{fid}" cx="50%" cy="48%" r="68%">'
            f'<stop offset="40%" stop-color="black" stop-opacity="0"/>'
            f'<stop offset="100%" stop-color="black" stop-opacity="{strength:.3f}"/>'
            f"</radialGradient>"
        )
        self._emit(f'<rect x="0" y="0" width="{W}" height="{H}" fill="url(#{fid})"/>')

    def glass(self):
        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(layer, "RGBA")
        for i in range(int(28 * self.s)):
            a = int(70 * (1 - i / (28 * self.s)) ** 1.4)
            d.rectangle([0, i, self.im.size[0], i + 1], fill=(0, 0, 0, a))
        for i in range(int(110 * self.s)):
            a = int(28 * (1 - i / (110 * self.s)) ** 1.6)
            d.rectangle([0, i, self.im.size[0], i + 1], fill=(255, 255, 255, a))
        self.im.alpha_composite(layer)
        self.draw = ImageDraw.Draw(self.im, "RGBA")
        gid, sid = self._new_id("glass"), self._new_id("shade")
        self.svg_defs.append(
            f'<linearGradient id="{sid}" x1="0" y1="0" x2="0" y2="1">'
            f'<stop offset="0%" stop-color="black" stop-opacity="0.28"/>'
            f'<stop offset="8%" stop-color="black" stop-opacity="0"/>'
            f"</linearGradient>"
        )
        self.svg_defs.append(
            f'<linearGradient id="{gid}" x1="0" y1="0" x2="0" y2="1">'
            f'<stop offset="0%" stop-color="white" stop-opacity="0.11"/>'
            f'<stop offset="22%" stop-color="white" stop-opacity="0"/>'
            f"</linearGradient>"
        )
        self._emit(f'<rect x="0" y="0" width="{W}" height="{H}" fill="url(#{sid})"/>')
        self._emit(f'<rect x="0" y="0" width="{W}" height="{H}" fill="url(#{gid})"/>')

    @contextmanager
    def transformed(self, rotate_cw=0, origin=(0, 0)):
        """Draw into a layer, then rotate clockwise about origin (layout coords)."""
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
                layer = layer.rotate(
                    -rotate_cw, center=(ox, oy),
                    resample=Image.Resampling.BICUBIC, expand=False,
                )
            old_im.alpha_composite(layer)
            self.im = old_im
            self.draw = ImageDraw.Draw(old_im, "RGBA")
            self.svg_body = old_body
            self._emit(
                f'<g transform="rotate({rotate_cw:.2f} {origin[0]:.2f} {origin[1]:.2f})">'
            )
            self.svg_body.extend(inner)
            self._emit("</g>")

    def text(self, x, y, s, size=16, fill="#FFFFFF", weight=700, anchor="mm", opacity=None):
        from PIL import ImageFont
        f = ImageFont.truetype(GEIST, max(1, int(round(size * self.s))))
        f.set_variation_by_axes([weight])
        self.draw.text((x * self.s, y * self.s), s, font=f, fill=self._col(fill, opacity), anchor=anchor)
        xml = (s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;"))
        ta = "middle" if anchor[0] == "m" else ("end" if anchor[0] == "r" else "start")
        db = "middle" if len(anchor) > 1 and anchor[1] == "m" else "alphabetic"
        self._emit(
            f'<text x="{x:.2f}" y="{y:.2f}" font-family="Geist, Helvetica, sans-serif" '
            f'font-size="{size:.1f}" font-weight="{weight}" fill="{self._svg_col(fill, opacity)}" '
            f'text-anchor="{ta}" dominant-baseline="{db}">{xml}</text>'
        )

    def finish(self, png_path: Path, svg_path: Path):

        out = self.im.convert("RGBA") if self.crisp else self.im.resize((W, H), Image.Resampling.LANCZOS)
        png_path.parent.mkdir(parents=True, exist_ok=True)
        out.save(png_path, "PNG", optimize=True)
        svg_path.parent.mkdir(parents=True, exist_ok=True)
        defs = "\n    ".join(self.svg_defs)
        body = "\n    ".join(self.svg_body)
        svg_path.write_text(
            f'<?xml version="1.0" encoding="UTF-8"?>\n'
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
            f'viewBox="0 0 {W} {H}" shape-rendering="{"crispEdges" if self.crisp else "geometricPrecision"}">\n'
            f"  <defs>\n    {defs}\n  </defs>\n"
            f"  {body}\n"
            f"</svg>\n"
        )
        return out
