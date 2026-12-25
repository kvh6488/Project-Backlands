#!/usr/bin/env python3
"""Build assets/landmarks.png: the pieces landmarks are put together from.

Usage:
    python tools/build_landmarks_sheet.py [--packs "../Asset packs"]

From the packs: the camp is LightBorne's tent and Pixel Crawler's bonfire, and the
collapsed shack is LightBorne's shanty with its roof brought down. The circle's
stones and the ruins are drawn here in the boulders' colours and flat-faced
style, 16 art px per cell.

The frame rectangles are in FRAMES below; src/render/landmark_renderer.cpp
holds the same numbers. Everything is quantized to the palette on the way out.

Requires numpy and Pillow. Deterministic.
"""
import argparse
import os

from PIL import Image, ImageDraw

from build_entrances_sheet import BR, G, GR, N, dots, hash01, line, rect, rgb
from quantize import ROOT, load_palette, quantize

SIZE = (256, 144)
# name: (x, y, w, h) in art px. Keep in step with landmark_renderer.cpp.
FRAMES = {
    "STONE_A": (0, 0, 16, 48),
    "STONE_B": (16, 0, 16, 48),
    "STONE_C": (32, 0, 16, 48),
    "TENT": (80, 48, 48, 64),
    "FIREPIT": (128, 48, 32, 48),
    "LOG": (160, 48, 32, 48),
    "WALL_LONG": (80, 0, 64, 48),
    "WALL_SHORT": (144, 0, 32, 48),
    "PILLAR": (176, 0, 16, 48),
    "STUMP": (192, 0, 16, 48),
    "RUBBLE": (208, 0, 32, 48),
    "SHACK": (0, 48, 80, 96),
}
OUT = "#2f190b"  # the boulders' outline
LIT, FACE, DIM, SHADE = N[5], N[4], N[3], "#483a20"


def canvas(name):
    return Image.new("RGBA", FRAMES[name][2:], (0, 0, 0, 0))


def tufts(img, seed):
    """Grass at the foot, so it stands in the ground and not on it."""
    y = img.height - 1
    for x in range(img.width):
        if img.getpixel((x, y - 2))[3] and hash01(x, 0, seed) < 0.55:
            dots(img, [(x, y)] + ([(x, y - 1)] if hash01(x, 1, seed) < 0.5 else []), GR[1 + x % 3])


def stone(name, outline, ridge, cap):
    """One slab: a lit left face, a dark right one, and a pale top edge.
    `ridge` is the line between the faces."""
    img = canvas(name)
    d = ImageDraw.Draw(img)
    d.polygon(outline, fill=rgb(FACE), outline=rgb(OUT))
    right = [p for p in outline if p[0] >= max(r[0] for r in ridge)]
    d.polygon(ridge + right[::-1] if ridge[0][1] > ridge[-1][1] else ridge[::-1] + right[::-1], fill=rgb(SHADE))
    d.polygon(cap, fill=rgb(LIT))
    d.polygon(outline, outline=rgb(OUT))
    for i in range(3):  # chips and cracks
        x, y = 4 + int(4 * hash01(i, 1, len(name) + ord(name[-1]))), 20 + 8 * i
        line(img, x, y, x + 2, y + 2, DIM)
    tufts(img, ord(name[-1]))
    return img


def stones():
    return {
        "STONE_A": stone("STONE_A", [(3, 46), (2, 20), (5, 10), (10, 8), (13, 14), (14, 46)],
                         [(10, 46), (10, 24), (9, 14)], [(5, 11), (10, 9), (10, 15), (6, 18), (3, 20)]),
        "STONE_B": stone("STONE_B", [(1, 46), (3, 24), (7, 16), (12, 19), (14, 28), (14, 46)],
                         [(10, 46), (11, 32), (9, 22)], [(4, 24), (7, 17), (10, 20), (8, 26)]),
        "STONE_C": stone("STONE_C", [(2, 46), (4, 14), (9, 4), (12, 8), (13, 46)],
                         [(9, 46), (10, 22), (9, 10)], [(5, 14), (9, 5), (10, 10), (7, 18)]),
    }


def masonry(name, top, x0=0, x1=None):
    """A wall face of grey blocks. top(x) is the first row that still stands."""
    img = canvas(name)
    x1 = img.width - 1 if x1 is None else x1
    H = img.height
    for x in range(x0, x1 + 1):
        t = top(x)
        for y in range(t, H - 1):
            course = (H - 1 - y) // 6
            in_course = (H - 1 - y) % 6
            joint = (x + (course % 2) * 5 + int(3 * hash01(course, 7))) % 10 == 0
            tone = hash01((x + (course % 2) * 5) // 10, course, 5)
            c = FACE if tone < 0.55 else DIM if tone < 0.85 else "#665932"
            if in_course == 5:
                c = LIT if tone < 0.7 else FACE
            if in_course == 0 or joint:
                c = N[2]
            if y > H - 8 and hash01(x, y, 9) < 0.25:
                c = GR[2]
            dots(img, [(x, y)], c)
        # The broken top seen from above: a pale ledge behind the face.
        dots(img, [(x, y) for y in range(t, min(t + 3, H - 1))], N[6] if x % 7 else LIT)
        dots(img, [(x, t - 1), (x, t + 3)], OUT)
    for y in range(H):  # close the outline
        for x in range(img.width):
            if img.getpixel((x, y))[3]:
                for nx in (x - 1, x + 1):
                    if not (0 <= nx < img.width) or not img.getpixel((nx, y))[3]:
                        dots(img, [(x, y)], OUT)
                        break
    rect(img, x0, H - 2, x1, H - 2, OUT)
    tufts(img, len(name))
    return img


def steps(points):
    """A ragged skyline: flat runs, one block wide or more, no slopes."""
    def top(x):
        for limit, y in points:
            if x < limit:
                return y
        return points[-1][1]
    return top


def rubble():
    img = canvas("RUBBLE")
    d = ImageDraw.Draw(img)
    for x, y, w, h in ((3, 38, 10, 7), (12, 35, 9, 10), (20, 40, 9, 6), (8, 42, 7, 5)):
        block = [(x, y + 3), (x + 3, y), (x + w - 2, y + 1), (x + w, y + h), (x + 1, y + h)]
        d.polygon(block, fill=rgb(FACE), outline=rgb(OUT))
        d.line([(x + 2, y + 2), (x + w - 3, y + 2)], fill=rgb(LIT))
        d.line([(x + 2, y + h - 1), (x + w - 2, y + h - 1)], fill=rgb(SHADE))
    return img


def tent(packs):
    """LightBorne's tent, its canvas bleached from teal to cream so that it
    stands out from the trees."""
    img = Image.open(os.path.join(packs, "LightBorne 1.1v/Structures/green tent.png")).convert("RGBA").crop((96, 0, 144, 64))
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = img.getpixel((x, y))
            if a and max(g, b) > r:  # canvas; the frame and floor are red-brown
                light = (r + g + b) / 3
                img.putpixel((x, y), rgb(BR[6] if light < 58 else "#cc9770" if light < 68 else "#d8b289" if light < 78 else "#edd19a"))
    tufts(img, 5)
    return img


def camp_piece(packs, name, box):
    """A cold fire or a log, from Pixel Crawler's bonfires, on the bottom row."""
    src = Image.open(os.path.join(packs, "Pixel Crawler - Free Pack 2.11/Pixel Crawler - Free Pack",
                                  "Environment/Structures/Stations/Bonfire/Bonfire.png")).convert("RGBA").crop(box)
    img = canvas(name)
    img.alpha_composite(src, (0, 48 - src.height))
    return img


def shack(packs):
    """The shanty with its roof caved in: the right slope is mostly gone, down
    to the rafters, and the ridge has dropped with it."""
    img = Image.open(os.path.join(packs, "LightBorne 1.1v/Structures/shanty.png")).convert("RGBA").crop((0, 0, 80, 96))
    clear = (0, 0, 0, 0)
    # The skyline from the ridge down the right slope, broken off in steps.
    sky = steps([(30, 0), (34, 13), (39, 19), (47, 27), (54, 24), (61, 33), (67, 36), (80, 0)])
    for x in range(30, 80):
        for y in range(sky(x)):
            img.putpixel((x, y), clear)
    # Below it, what is left of that slope has holes, dark inside.
    hole = Image.new("L", img.size, 0)
    d = ImageDraw.Draw(hole)
    d.polygon([(43, 30), (52, 27), (61, 36), (70, 45), (73, 58), (66, 60), (58, 50), (49, 44)], fill=255)
    d.polygon([(12, 38), (20, 30), (25, 33), (22, 42), (15, 46)], fill=255)
    for y in range(96):
        for x in range(80):
            if hole.getpixel((x, y)) and img.getpixel((x, y))[3]:
                rafter = (x + y) % 13 in (0, 1, 2)
                img.putpixel((x, y), rgb((BR[4], BR[3], BR[1])[(x + y) % 13] if rafter else N[0]))
    # Outline whatever the breaks left bare.
    solid = [[img.getpixel((x, y))[3] > 0 for x in range(80)] for y in range(96)]
    for y in range(1, 60):
        for x in range(28, 79):
            if solid[y][x] and not (solid[y - 1][x] and solid[y][x - 1] and solid[y][x + 1]):
                dots(img, [(x, y)], G[0])
    # Two beams have come down across the front, and planks off the wall.
    for x0, y0, x1, y1 in ((36, 60, 74, 90), (6, 91, 34, 86)):
        for k, c in ((-1, OUT), (0, BR[7]), (1, BR[4]), (2, OUT)):
            line(img, x0, y0 + k, x1, y1 + k, c)
    rect(img, 8, 80, 15, 86, N[0])
    tufts(img, 4)
    return img


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--packs", default=os.path.join(ROOT, "../Asset packs"))
    args = ap.parse_args()
    art = {
        **stones(),
        "TENT": tent(args.packs),
        "FIREPIT": camp_piece(args.packs, "FIREPIT", (32, 18, 64, 50)),
        "LOG": camp_piece(args.packs, "LOG", (0, 118, 32, 135)),
        "WALL_LONG": masonry("WALL_LONG", steps([(9, 10), (22, 5), (31, 14), (40, 21), (52, 27), (64, 35)])),
        "WALL_SHORT": masonry("WALL_SHORT", steps([(7, 27), (15, 19), (25, 13), (32, 24)])),
        "PILLAR": masonry("PILLAR", steps([(6, 6), (11, 9), (16, 13)]), 1, 14),
        "STUMP": masonry("STUMP", steps([(5, 31), (10, 27), (16, 34)]), 1, 14),
        "RUBBLE": rubble(),
        "SHACK": shack(args.packs),
    }
    sheet = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    for name, (x, y, w, h) in FRAMES.items():
        assert art[name].size == (w, h), (name, art[name].size)
        sheet.paste(art[name], (x, y))
    pal_rgb, pal_lab = load_palette(os.path.join(ROOT, "assets/palette.json"))
    out = quantize(sheet, pal_rgb, pal_lab)
    out = out if isinstance(out, Image.Image) else Image.fromarray(out)
    path = os.path.join(ROOT, "assets/landmarks.png")
    out.save(path)
    print("wrote", path, out.size)


if __name__ == "__main__":
    main()
