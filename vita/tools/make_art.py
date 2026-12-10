#!/usr/bin/env python3
"""LiveArea images for the Vita (icon0 128x128, bg 840x500, startup 280x158), drawn here as pixel
art in the style of the original game (planet of dirt with a grass rim, gold and diamonds, little
workers). Saved as 8-bit palette PNGs (the LiveArea shows nothing else). The version number is
stamped on later by stamp_version.py.  Usage: make_art.py <out_dir>"""
import math, os, random, sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "..", "assets", "fonts", "Murecho-ExtraBold.ttf")

DIRT, DIRT_S = (133, 84, 5), (60, 180, 90)
GOLD, DIA = (222, 176, 24), (130, 192, 207)
SKY_T, SKY_B = (237, 253, 255), (185, 230, 250)
HEADS = [(252, 220, 210), (245, 192, 157), (219, 177, 137), (178, 92, 32), (134, 76, 43)]


def wig(c, v, rnd):
    return tuple(max(0, min(255, x + rnd.randint(-v, v))) for x in c)


def planet(radius, seed):
    """Returns {(x,y): color} like CircularPlanet: rays with a wobbly radius, gold and diamonds."""
    rnd = random.Random(seed)
    px = {}
    size = int(2 * (radius + radius * 3 / 35 + 1))
    c = size // 2
    r_prev = radius
    th = 0.0
    while th < 2 * math.pi:
        r = max(radius * 0.92, min(radius * 1.08, r_prev * (1 + rnd.uniform(-0.03, 0.03))))
        r_prev = r
        rr = 0.0
        while rr < r:
            x, y = round(rr * math.cos(th) + c), round(rr * math.sin(th) + c)
            if (x, y) not in px:
                d = r - rr
                gold = rnd.random() * 100 < 6 + 2 * d / r
                dia = not gold and rnd.random() * 100 < 3 + 37 * d / r
                px[(x, y)] = GOLD if gold else DIA if dia else DIRT
            rr += 0.7
        th += 0.7 / (radius * 1.1)
    out = {}
    for (x, y), col in px.items():
        surf = any((x + dx, y + dy) not in px for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
        dist = max(0.0, min(radius - math.hypot(x - c, y - c), radius))
        dark = max(0.0, min(1.0, 2 * dist / radius - (dist / radius) ** 2))
        if surf:
            col = DIRT_S if col == DIRT else col
            dark = 0
        elif col != DIRT and dark > 0.15:
            col = DIRT
        col = wig(col, 10, rnd)
        out[(x, y)] = tuple(int(v * (1 - dark * 0.9)) for v in col)
    return out, size, c


def sky(w, h, band):
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)
    n = max(2, (h + band - 1) // band)
    for i in range(n):
        t = i / (n - 1)
        col = tuple(int(a + (b - a) * t) for a, b in zip(SKY_T, SKY_B))
        d.rectangle([0, i * band, w, (i + 1) * band], fill=col)
    return im


def draw_planet(im, radius, seed, cx, cy, z, guys=8):
    pxs, size, c = planet(radius, seed)
    d = ImageDraw.Draw(im)
    for (x, y), col in pxs.items():
        X, Y = cx + (x - c) * z, cy + (y - c) * z
        d.rectangle([X, Y, X + z - 1, Y + z - 1], fill=col)
    rnd = random.Random(seed + 1)
    surf = [(x, y) for (x, y) in pxs if (x, y - 1) not in pxs and y < c]
    rnd.shuffle(surf)
    for (x, y) in surf[:guys]:
        X, Y = cx + (x - c) * z, cy + (y - 1 - c) * z
        d.rectangle([X, Y, X + z - 1, Y + z - 1], fill=(87, 125, 180) if rnd.random() > 0.2 else (214, 58, 41))
        d.rectangle([X, Y - z, X + z - 1, Y - 1], fill=rnd.choice(HEADS))


def text(im, s, size, x, y, anchor="la", fill=(70, 40, 20)):
    d = ImageDraw.Draw(im)
    f = ImageFont.truetype(FONT, size)
    for ox, oy in ((-3, 0), (3, 0), (0, -3), (0, 3), (-2, -2), (2, 2), (-2, 2), (2, -2)):
        d.text((x + ox, y + oy), s, font=f, fill=(255, 250, 235), anchor=anchor)
    d.text((x, y), s, font=f, fill=fill, anchor=anchor)


def pal(im):
    return im.convert("RGB").quantize(colors=256, method=Image.Quantize.MEDIANCUT)


def main(out):
    os.makedirs(os.path.join(out, "livearea", "contents"), exist_ok=True)
    # icon
    ic = sky(128, 128, 8)
    draw_planet(ic, 13, 7, 64, 70, 4, guys=5)
    pal(ic).save(os.path.join(out, "icon0.png"), optimize=True)
    # bg 840x500
    bg = sky(840, 500, 20)
    draw_planet(bg, 22, 3, 600, 270, 8, guys=12)
    text(bg, "Little Dig Game", 64, 40, 70)
    text(bg, "Grabe. Forsche. Opfere.", 30, 44, 160, fill=(60, 60, 70))
    pal(bg).save(os.path.join(out, "livearea", "contents", "bg.png"), optimize=True)
    # startup 280x158
    st = sky(280, 158, 8)
    draw_planet(st, 13, 5, 205, 84, 4, guys=6)
    text(st, "Little Dig", 30, 14, 34)
    text(st, "Game", 30, 14, 72)
    pal(st).save(os.path.join(out, "livearea", "contents", "startup.png"), optimize=True)


if __name__ == "__main__":
    main(sys.argv[1])
