#!/usr/bin/env python3
"""Build assets/mobs.png and assets/weapons.png.

Usage:  python tools/build_mobs_sheet.py ["../Asset packs"]

mobs.png is every mob of the Mobs/ pack on one sheet of 32x32 frames, one mob a
row, so the renderer needs one table and no per-sheet special cases:

    columns 0-3 idle, 4-7 walk, 8-14 attack, 15-16 hurt (the second is the
    white flash), 17-22 dying

A mob with fewer frames leaves the rest blank; MobRenderer's kFrames holds the
counts and must match what this prints. Every walker's feet are moved to the
bottom row of its frame, so all of them stand on the same line.

The rows after the mobs are the DARK family again with everything but the eyes
erased. They are drawn over the corridor's light mask, so eyes are all there is
to see of a mob outside the light.

The pack is drawn at 32x32 a frame but its figures are 14x17, the player's
size: it is already 16px art and must NOT go through downsample_sheet.py.

weapons.png is ours: the bat's 16x16 icon in the corner, and under it the bat in
his hand at 24 angles, 32x32 a frame, each gripped at the middle of its frame.
The first points right and they go round clockwise, 15 degrees at a time. They
are drawn rather than turned in the game, because turning pixel art leaves
its pixels off the grid that everything else is on.
"""
import math
import os
import sys

import numpy as np
from PIL import Image

import quantize as q

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
F = 32
IDLE, WALK, ATTACK, HURT, DEATH, COLS = 0, 4, 8, 15, 17, 23

# name in MobType order: file, attack row or None (flyers bite as they fly),
# hurt frames, dying frames, all as (row, column)
WALKER = dict(attack=2, hurt=[(3, 0), (3, 1)], death=[(4, 0)] + [(5, i) for i in range(5)])
FIRST = dict(WALKER, hurt=[(3, 0), (4, 1)])  # sheet 1 keeps its flash a row down
FLYER = dict(attack=1, hurt=[(2, 0), (2, 1)], death=[(3, i) for i in range(5)])
BOSS = dict(attack=2, hurt=[(3, 0), (3, 1)], death=[(4, i) for i in range(6)])
MOBS = [
    ("SHAMBLER", "LEVEL-1/MINION_1", FIRST), ("BITER", "LEVEL-1/MINION_2", WALKER),
    ("GNASHER", "LEVEL-1/MINION_3", WALKER), ("WRAITH", "LEVEL-1/MINION_4", FLYER),
    ("SKELETON", "LEVEL-3/MINION_11", WALKER), ("PALE_GIANT", "LEVEL-1/LV1_BOSS", BOSS),
    ("STALKER", "LEVEL-2/MINION_5", WALKER), ("HUNTER", "LEVEL-2/MINION_6", WALKER),
    ("BRUTE", "LEVEL-2/MINION_7", WALKER), ("SHRIEKER", "LEVEL-2/MINION_8", FLYER),
    ("HOODED_ONE", "LEVEL-2/LEVEL_2_BOSS", BOSS),
]
FIRST_DARK = 6


def frame(sheet, row, col):
    return sheet.crop((col * F, row * F, col * F + F, row * F + F))


def drop(img, by):
    out = Image.new("RGBA", (F, F))
    out.alpha_composite(img, (0, by))
    return out


def eyes_only(img, name):
    """Keeps the bright eye pixels of a frame: red, lime, or the brute's one
    pale glint, which is the only bright pixel above his teeth."""
    a = np.array(img)
    r, g, b = (a[..., i].astype(int) for i in range(3))
    if name == "STALKER":
        keep = (r > 150) & (g < 90) & (b < 110)
    elif name == "BRUTE":
        keep = (r > 170) & (g > 170) & (b > 170)
        ys = np.nonzero(keep & (a[..., 3] > 0))[0]
        if len(ys):
            keep[ys.min() + 2:] = False
    else:
        keep = (g > 130) & (g - b > 60) & (g - r > 15)
        # The mouth glows too when it bites; eyes are the topmost of it.
        ys = np.nonzero(keep & (a[..., 3] > 0))[0]
        if len(ys):
            keep[ys.min() + 4:] = False
    a[~keep] = 0
    return Image.fromarray(a)


PAL = {"#": (32, 28, 28), "l": (214, 170, 110), "m": (170, 115, 65),
       "d": (115, 70, 42), "g": (70, 60, 60)}
SKIN, SKIN_SHADE = (204, 151, 112), (167, 101, 62)
ANGLES = 24


def held(degrees):
    """The bat and the hand on it, as one 32x32 frame.

    Every pixel is asked how far along the bat it is and how far off its axis,
    which is enough to say whether it is wood, tape or neither. The outline is
    whatever touches one that is.
    """
    long, back = 13.0, -2.2  # from the hand to the tip, and to the knob
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    # The side that faces up is the lit one; straight up or down, the left.
    lit = 1 if -c + 0.35 * s > 0 else -1
    wood = {}
    for y in range(F):
        for x in range(F):
            dx, dy = x + 0.5 - F / 2, y + 0.5 - F / 2
            along, off = dx * c + dy * s, dy * c - dx * s
            half = 0.75 + 0.75 * min(1.0, max(0.0, (along - 3.6) / 3.5))
            if along > long - 0.8:
                half -= 0.45  # rounded off
            if not back <= along <= long or abs(off) > half:
                continue
            if along < 2.6:
                tone = "d" if along < -1.2 else "g"
            else:
                tone = "l" if off * lit > 0.35 else "d" if off * lit < -0.75 else "m"
            wood[x, y] = PAL[tone]
    out = Image.new("RGBA", (F, F))
    for x, y in wood:
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            out.putpixel((nx, ny), PAL["#"] + (255,))
    for at, colour in wood.items():
        out.putpixel(at, colour + (255,))
    for x in (F // 2 - 1, F // 2):
        out.putpixel((x, F // 2 - 1), SKIN + (255,))
        out.putpixel((x, F // 2), SKIN_SHADE + (255,))
    return out


def bat():
    icon = """
............###.
...........#llm#
..........#lllm#
.........#lllmd#
........#lllmd#.
.......#lllmd#..
.......#llmd#...
......#llmd#....
.....#lmd##.....
.....#md#.......
....#gg#........
...#gg#.........
..#gg#..........
.#dg#...........
.#dd#...........
..##............"""
    out = Image.new("RGBA", (ANGLES * F, 16 + F))
    for y, line in enumerate(icon.strip().split("\n")):
        for x, c in enumerate(line):
            if c != ".":
                out.putpixel((x, y), PAL[c] + (255,))
    for i in range(ANGLES):
        out.paste(held(i * 360 / ANGLES), (i * F, 16))
    return out


def main():
    packs = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "..", "Asset packs")
    dark = MOBS[FIRST_DARK:]
    sheet = Image.new("RGBA", (COLS * F, (len(MOBS) + len(dark)) * F))
    for row, (name, path, plan) in enumerate(MOBS):
        src = Image.open(os.path.join(packs, "Mobs", path + ".png")).convert("RGBA")
        across = min(src.width // F, 7)
        attack = [(plan["attack"], i) for i in range(across)
                  if frame(src, plan["attack"], i).getbbox()]
        cells = [(IDLE + i, (0, i)) for i in range(4)] + [(WALK + i, (1, i)) for i in range(4)]
        cells += [(ATTACK + i, c) for i, c in enumerate(attack)]
        cells += [(HURT + i, c) for i, c in enumerate(plan["hurt"])]
        cells += [(DEATH + i, c) for i, c in enumerate(plan["death"])]
        by = 0 if plan is FLYER else F - frame(src, 0, 0).getbbox()[3]
        for col, at in cells:
            sheet.paste(drop(frame(src, *at), by), (col * F, row * F))
        print(f"{name:11} attack {len(attack)}  death {len(plan['death'])}")

    palette = q.load_palette(os.path.join(ROOT, "assets", "palette.json"))
    sheet = q.quantize(sheet, *palette)
    for i, (name, _, _) in enumerate(dark):
        for col in range(HURT):
            img = frame(sheet, FIRST_DARK + i, col)
            sheet.paste(eyes_only(img, name), (col * F, (len(MOBS) + i) * F))
    sheet.save(os.path.join(ROOT, "assets", "mobs.png"))
    q.quantize(bat(), *palette).save(os.path.join(ROOT, "assets", "weapons.png"))


if __name__ == "__main__":
    main()
