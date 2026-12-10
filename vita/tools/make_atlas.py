#!/usr/bin/env python3
"""Builds the sprite atlas from the original game's images (static/, MIT, Alexander Douglas) and a few
own pixel icons drawn below. Usage: make_atlas.py <out.raw> <out.h>
(raw = "PRAW", w, h as uint32 LE, then RGBA rows; the Vita samples it with nearest filtering)."""
import os, struct, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
STATIC = os.path.join(HERE, "..", "..", "static")
W, H = 512, 512

# order = AV_* enum in game.h
AVATARS = [
    ("FOREMAN", "foreman"), ("FOREMAN_DIAMONDS", "foreman_diamonds"), ("RESEARCHER", "researcher"),
    ("RESEARCHER_SEMI", "researcher_semi_religious"), ("RESEARCHER_RELIGIOUS", "researcher_religious"),
    ("SERPENT_DISGUISE", "serpent_disguise"), ("SERPENT_PARTIAL", "serpent_partial_disguise"), ("SERPENT", "serpent"),
    ("SERPENT_DEATH", "serpent_death"), ("COMPANY", "company_communication"), ("LEADER", "company_leader"),
    ("LEADER_CENSORED", "company_leader_censored"), ("LEADER_DEATH", "company_leader_death"),
    ("LEADER_CENSORED_DEATH", "company_leader_censored_death"), ("DEV", "dev"),
]

# own 9x9 pixel icons ('.' transparent)
PAL = {
    "k": (40, 30, 20, 255), "y": (240, 200, 40, 255), "Y": (255, 236, 130, 255), "o": (190, 130, 20, 255),
    "w": (250, 250, 250, 255), "g": (150, 150, 150, 255), "G": (90, 90, 90, 255), "b": (120, 80, 40, 255),
    "s": (87, 125, 180, 255), "h": (245, 192, 157, 255), "r": (214, 58, 41, 255), "c": (130, 200, 255, 255),
    "p": (160, 90, 184, 255), "l": (93, 140, 194, 255), "t": (80, 230, 180, 255), "m": (235, 120, 220, 255),
}
ICONS = {
    "COIN": [  # Aspis: a small round shield (the original uses a Font Awesome shield)
        "..kkkkk..",
        ".kyyyyyk.",
        "kyYYyyyyk",
        "kyYyoyyyk",
        "kyyoooyyk",
        "kyyyoyyok",
        ".kyyyyok.",
        "..kyyok..",
        "...kkk...",
    ],
    "PICK": [
        ".gggggg..",
        "g......g.",
        "....b..g.",
        "...b.....",
        "..b......",
        ".b.......",
        "b........",
        ".........",
        ".........",
    ],
    "SKULL": [
        "..wwwww..",
        ".wwwwwww.",
        "wwwwwwwww",
        "wkkwwwkkw",
        "wkkwwwkkw",
        "wwwwkwwww",
        ".wwwwwww.",
        "..wkwkw..",
        "..wwwww..",
    ],
    "GUY": [
        ".........",
        "...hhh...",
        "...hhh...",
        "...hhh...",
        "..sssss..",
        "..sssss..",
        "..sssss..",
        "..s...s..",
        "..s...s..",
    ],
    "CLOCK": [
        "..wwwww..",
        ".w..k..w.",
        "w...k...w",
        "w...k...w",
        "w...kkk.w",
        "w.......w",
        "w.......w",
        ".w.....w.",
        "..wwwww..",
    ],
    "SHIELD": [
        "lllllllll",
        "lcccccccl",
        "lcwccccc l".replace(" ", ""),
        "lcwccccl.",
        ".lccccl..",
        ".lccccl..",
        "..lccl...",
        "..lccl...",
        "...ll....",
    ],
    "KARMA": [
        "....y....",
        "...yYy...",
        "y..yYy..y",
        ".yyYYYyy.",
        "..YYwYY..",
        ".yyYYYyy.",
        "y..yYy..y",
        "...yYy...",
        "....y....",
    ],
    "FLASK": [
        "...ggg...",
        "...g.g...",
        "...g.g...",
        "..g...g..",
        "..gtttg..",
        ".gttmttg.",
        ".gtttttg.",
        "gtttmtttg",
        ".ggggggg.",
    ],
    "CURSOR": [
        "w........",
        "ww.......",
        "wkw......",
        "wkkw.....",
        "wkkkw....",
        "wkkkkw...",
        "wkkww....",
        "ww.kw....",
        "....w....",
    ],
    "LOCK": [
        "..ggggg..",
        ".g.....g.",
        ".g.....g.",
        "yyyyyyyyy",
        "yoooooooy",
        "yooo.oooy",
        "yooo.oooy",
        "yoooooooy",
        "yyyyyyyyy",
    ],
    "SPEAKER": [
        "....w....",
        "...ww..w.",
        "wwwww...w",
        "wwwww.w.w",
        "wwwww.w.w",
        "wwwww.w.w",
        "wwwww...w",
        "...ww..w.",
        "....w....",
    ],
}


def icon(rows):
    rows = [r.ljust(9, ".")[:9] for r in rows]
    im = Image.new("RGBA", (9, 9), (0, 0, 0, 0))
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            if ch in PAL:
                im.putpixel((x, y), PAL[ch])
    return im


def load(name):
    return Image.open(os.path.join(STATIC, name + ".png")).convert("RGBA")


def main(out_raw, out_h):
    items = []
    for key, f in AVATARS:
        items.append(("AV_" + key, load(f + "_avatar")))
    for key, f in (("VICTORY", "victory_256"), ("DEFEAT", "defeat_256")):
        im = load(f)
        items.append((key, im.resize((64, 64), Image.NEAREST)))  # 4x pixel art -> 1x
    b = load("banner")
    items.append(("BANNER", b.resize((47, 6), Image.NEAREST)))
    for key, rows in ICONS.items():
        items.append(("I_" + key, icon(rows)))

    atlas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    rects = []
    x = y = 1
    rowh = 0
    for name, im in items:
        w, h = im.size
        if x + w + 1 > W:
            x = 1
            y += rowh + 2
            rowh = 0
        atlas.paste(im, (x, y))
        rects.append((name, x, y, w, h))
        x += w + 2
        rowh = max(rowh, h)
    assert y + rowh < H, "atlas too small"

    with open(out_raw, "wb") as f:
        f.write(b"PRAW" + struct.pack("<II", W, H))
        f.write(atlas.tobytes())
    with open(out_h, "w") as f:
        f.write("// generated by tools/make_atlas.py - do not edit\n#pragma once\n")
        f.write("#define ATLAS_W %d\n#define ATLAS_H %d\nenum {\n" % (W, H))
        for r in rects:
            f.write("  SPR_%s,\n" % r[0])
        f.write("  SPR_COUNT\n};\nstatic const unsigned short SPR_RECT[SPR_COUNT][4] = {\n")
        for r in rects:
            f.write("  { %d, %d, %d, %d },\n" % r[1:])
        f.write("};\n")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
