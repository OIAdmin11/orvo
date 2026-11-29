#!/usr/bin/env python3
"""Sample inputs for tools/screen_sim: two procedural 'photos' (cover-scaled to 880x528 RGB565,
exactly what the firmware's decoder hands the slideshow) + a sample calendar push."""
import json, math, os, random, struct
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "samples")
os.makedirs(OUT, exist_ok=True)
PW, PH = 880, 528

def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

def sunset():
    W, H = 1600, 960
    im = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(im)
    for y in range(H):
        t = y / (H * 0.62)
        c = lerp((38, 54, 120), (247, 150, 92), min(1, t)) if t < 1 else lerp((247, 150, 92), (255, 196, 120), min(1, (t - 1) * 3))
        d.line([(0, y), (W, y)], fill=c)
    d.ellipse([W * .58, H * .38, W * .58 + 190, H * .38 + 190], fill=(255, 226, 160))
    glow = Image.new("RGB", (W, H), (0, 0, 0)); gd = ImageDraw.Draw(glow)
    gd.ellipse([W * .5, H * .25, W * .78, H * .7], fill=(120, 60, 20)); glow = glow.filter(ImageFilter.GaussianBlur(90))
    from PIL import ImageChops
    im = ImageChops.add(im, glow)
    d = ImageDraw.Draw(im)
    random.seed(4)
    for layer, (col, base, amp) in enumerate([((92, 70, 110), .60, 120), ((60, 44, 82), .68, 90), ((34, 26, 52), .78, 70)]):
        pts = [(0, H)]
        x = 0
        while x <= W:
            y = H * base - amp * (0.6 * math.sin(x / 210 + layer * 2) + 0.4 * math.sin(x / 77 + layer)) - random.random() * 18
            pts.append((x, y)); x += 24
        pts.append((W, H)); d.polygon(pts, fill=col)
    # lake with reflection
    lake_top = int(H * .82)
    refl = im.crop((0, int(H * .64), W, lake_top)).transpose(Image.FLIP_TOP_BOTTOM).resize((W, H - lake_top))
    refl = Image.blend(refl, Image.new("RGB", refl.size, (30, 36, 70)), .45).filter(ImageFilter.GaussianBlur(3))
    im.paste(refl, (0, lake_top))
    d = ImageDraw.Draw(im)
    for i in range(40):
        y = lake_top + 8 + i * 4; w = random.randint(40, 220); x = W * .6 + random.randint(-200, 120)
        d.line([(x, y), (x + w, y)], fill=(255, 210, 150), width=1)
    return im

def beach():
    W, H = 1600, 1000
    im = Image.new("RGB", (W, H)); d = ImageDraw.Draw(im)
    for y in range(H):
        t = y / H
        if t < .5: c = lerp((120, 190, 238), (205, 236, 250), t / .5)
        elif t < .66: c = lerp((22, 140, 170), (60, 190, 196), (t - .5) / .16)
        else: c = lerp((236, 214, 172), (246, 230, 196), (t - .66) / .34)
        d.line([(0, y), (W, y)], fill=c)
    random.seed(9)
    for i in range(7):
        cx, cy = random.randint(0, W), random.randint(60, 380); r = random.randint(60, 140)
        cl = Image.new("L", (W, H), 0); ImageDraw.Draw(cl).ellipse([cx - r * 2, cy - r * .6, cx + r * 2, cy + r * .6], fill=200)
        cl = cl.filter(ImageFilter.GaussianBlur(40)); im = Image.composite(Image.new("RGB", (W, H), (255, 255, 255)), im, cl)
    d = ImageDraw.Draw(im)
    for i in range(6):
        y = int(H * .64) + i * 9
        d.arc([-200, y - 40, W + 200, y + 40], 0, 180, fill=(255, 255, 255), width=3)
    # palm silhouette
    tx = W * .18
    for k in range(60):
        t = k / 60; d.ellipse([tx + 90 * t * t - 14, H * .95 - t * 560 - 14, tx + 90 * t * t + 14, H * .95 - t * 560 + 14], fill=(40, 52, 40))
    top = (tx + 90, H * .95 - 560)
    for a in range(0, 360, 40):
        ang = math.radians(a)
        for k in range(26):
            t = k / 26
            x = top[0] + math.cos(ang) * 230 * t; y = top[1] + math.sin(ang) * 120 * t + 120 * t * t
            r = 16 * (1 - t) + 3
            d.ellipse([x - r, y - r, x + r, y + r], fill=(36, 70, 44))
    return im.filter(ImageFilter.GaussianBlur(0.8))

def cover(im):
    s = max(PW / im.width, PH / im.height)
    im = im.resize((math.ceil(im.width * s), math.ceil(im.height * s)), Image.LANCZOS)
    x, y = (im.width - PW) // 2, (im.height - PH) // 2
    return im.crop((x, y, x + PW, y + PH))

def save565(im, path):
    px = im.convert("RGB").tobytes()
    out = bytearray()
    for i in range(0, len(px), 3):
        r, g, b = px[i], px[i + 1], px[i + 2]
        out += struct.pack("<H", ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    open(path, "wb").write(out)

for name, fn in [("sunset", sunset), ("beach", beach)]:
    im = cover(fn())
    im.save(os.path.join(OUT, name + ".jpg"), quality=88)
    save565(im, os.path.join(OUT, name + ".rgb565"))
    print("sample", name)

# two made-up cover arts for the Now Playing mockups (280x280, what the firmware decodes artwork to)
AW = 280
def album_art():
    S = 840
    im = Image.new("RGB", (S, S)); d = ImageDraw.Draw(im)
    for y in range(S):
        d.line([(0, y), (S, y)], fill=lerp((40, 28, 92), (250, 120, 110), (y / S) ** 1.3))
    # striped sun
    sun = Image.new("L", (S, S), 0); sd = ImageDraw.Draw(sun)
    sd.ellipse([S * .22, S * .18, S * .78, S * .74], fill=255)
    for i in range(7):
        y = S * .5 + i * 30; sd.rectangle([0, y, S, y + 8 + i * 2], fill=0)
    sun_col = Image.new("RGB", (S, S)); scd = ImageDraw.Draw(sun_col)
    for y in range(S):
        scd.line([(0, y), (S, y)], fill=lerp((255, 220, 120), (255, 90, 140), min(1, max(0, (y - S * .18) / (S * .56)))))
    im = Image.composite(sun_col, im, sun.filter(ImageFilter.GaussianBlur(1.5)))
    d = ImageDraw.Draw(im)
    # mountains + perspective grid
    d.polygon([(0, S * .78), (S * .2, S * .6), (S * .38, S * .74), (S * .58, S * .55), (S * .8, S * .72), (S, S * .62), (S, S), (0, S)], fill=(30, 18, 60))
    for i in range(12):
        y = S * .8 + (i ** 1.6) * 7
        d.line([(0, y), (S, y)], fill=(255, 110, 170), width=2)
    for i in range(-8, 9):
        d.line([(S / 2 + i * 22, S * .8), (S / 2 + i * 150, S)], fill=(255, 110, 170), width=2)
    return im.resize((AW, AW), Image.LANCZOS)

def book_art():
    S = 840
    im = Image.new("RGB", (S, S)); d = ImageDraw.Draw(im)
    for y in range(S):
        d.line([(0, y), (S, y)], fill=lerp((16, 64, 74), (38, 128, 120), y / S))
    d.ellipse([S * .58, S * .12, S * .78, S * .32], fill=(250, 236, 200))
    for k, (col, base, amp) in enumerate([((20, 90, 96), .62, 26), ((12, 60, 70), .7, 20)]):
        pts = [(0, S)] + [(x, S * base + amp * math.sin(x / 60 + k * 2)) for x in range(0, S + 20, 20)] + [(S, S)]
        d.polygon(pts, fill=col)
    # lighthouse
    d.polygon([(S * .26, S * .62), (S * .3, S * .3), (S * .34, S * .3), (S * .38, S * .62)], fill=(244, 238, 226))
    for i in range(3):
        y = S * .36 + i * 80; d.rectangle([S * .27, y, S * .37, y + 24], fill=(200, 70, 60))
    d.rectangle([S * .285, S * .24, S * .355, S * .3], fill=(255, 220, 120))
    beam = Image.new("L", (S, S), 0); ImageDraw.Draw(beam).polygon([(S * .32, S * .27), (S, S * .1), (S, S * .36)], fill=90)
    im = Image.composite(Image.new("RGB", (S, S), (255, 240, 190)), im, beam.filter(ImageFilter.GaussianBlur(14)))
    d = ImageDraw.Draw(im)
    d.rectangle([0, S * .84, S, S * .86], fill=(230, 200, 140))
    return im.resize((AW, AW), Image.LANCZOS)

for name, fn in [("album", album_art), ("book", book_art)]:
    im = fn()
    im.save(os.path.join(OUT, name + ".jpg"), quality=90)
    save565(im, os.path.join(OUT, name + ".rgb565"))
    print("sample", name)

cal = {
    "now": 0,
    "calendars": [{"id": "calendar.family", "name": "Family"}, {"id": "calendar.personal", "name": "Personal"},
                  {"id": "calendar.us_holidays", "name": "Holidays"}],
    "events": [
        {"cal": "calendar.personal", "summary": "Stand-up with Ana", "start": "2026-11-16T08:00:00-06:00", "end": "2026-11-16T08:30:00-06:00", "location": "Video call"},
        {"cal": "calendar.family", "summary": "Dentist", "start": "2026-11-16T11:30:00-06:00", "end": "2026-11-16T12:15:00-06:00", "location": "Bright Smiles"},
        {"cal": "calendar.personal", "summary": "Pick up groceries", "start": "2026-11-16T17:30:00-06:00", "end": "2026-11-16T18:00:00-06:00", "location": ""},
        {"cal": "calendar.family", "summary": "Movie night", "start": "2026-11-16T19:30:00-06:00", "end": "2026-11-16T21:30:00-06:00", "location": "Living room"},
        {"cal": "calendar.family", "summary": "Mom\u2019s birthday", "start": "2026-11-17", "end": "2026-11-18", "location": ""},
        {"cal": "calendar.personal", "summary": "Robot club", "start": "2026-11-18T18:00:00-06:00", "end": "2026-11-18T19:30:00-06:00", "location": "Makerspace"},
        {"cal": "calendar.us_holidays", "summary": "Thanksgiving", "start": "2026-11-26", "end": "2026-11-27"},
    ],
}
json.dump(cal, open(os.path.join(OUT, "calendar.json"), "w"), indent=1)
print("sample calendar.json")
