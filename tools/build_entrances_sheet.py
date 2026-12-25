#!/usr/bin/env python3
"""Build assets/entrances.png: both ends of every maze entrance, plus the two
items that open them.

Usage:
    python tools/build_entrances_sheet.py [--packs "../Asset packs"]

From the packs: the lift (portal and sliding doors) is from Backrooms Lvl1,
the screwdriver from Backrooms Items, and the rocks round the lift are the
Pixel Crawler boulders the overworld's mountains already use. The hatch,
sinkhole, vent, ladder and stick are drawn here, in master-palette colours, at
16 art px per cell like everything else.

The frame rectangles are in FRAMES below; src/render/entrance_sprites.hpp
holds the same numbers. Everything is quantized to the palette on the way out.

Requires numpy and Pillow. Deterministic.
"""
import argparse
import math
import os

from PIL import Image, ImageDraw

from quantize import ROOT, load_palette, quantize

SIZE = (288, 160)
# name: (x, y, w, h) in art px. Keep in step with entrance_sprites.hpp.
FRAMES = {
    "STICK": (0, 0, 16, 16),
    "SCREWDRIVER": (16, 0, 16, 16),
    "SCREWDRIVER_GROUND": (32, 0, 16, 16),
    "HATCH_SHUT": (0, 16, 32, 32),
    "HATCH_OPEN": (32, 16, 32, 32),
    "SINKHOLE_SHUT": (64, 16, 48, 48),
    "SINKHOLE_OPEN": (112, 16, 48, 48),
    "VENT_SHUT": (0, 48, 16, 32),
    "VENT_OPEN": (16, 48, 16, 32),
    "HATCH_SNOWED": (160, 16, 32, 32),
    "VENT_SNOWED": (192, 16, 16, 32),
    "VENT_FLOODED": (192, 48, 16, 32),
    "HATCH_FLOODED": (112, 80, 64, 64),
    "VENT_POOL": (176, 80, 48, 48),
    "LADDER": (0, 80, 16, 36),
    "DUCT": (16, 80, 16, 48),
    "LIFT_MOUND": (32, 80, 80, 80),
    "LIFT_PORTAL": (208, 16, 48, 64),
    "LIFT_DOOR_L": (256, 16, 16, 32),
    "LIFT_DOOR_R": (272, 16, 16, 32),
}

N = ["#141517", "#2e2e2e", "#464646", "#626262", "#7e7e7e", "#9c9c9c", "#bdbdbd", "#d9d9da"]
G = ["#1d1c27", "#2b2b45", "#383847", "#474858", "#41564b", "#4b4d71", "#576477", "#717d8f", "#829da5"]
BR = ["#2f190b", "#4a2a19", "#663b27", "#7d4c2e", "#936340", "#ad5226", "#927e65", "#b17a4e"]
Y = ["#382e16", "#483a20", "#544527", "#665932", "#74653c"]
GR = ["#164e19", "#3c6723", "#53763e", "#55834c", "#6a8657"]


def rgb(h, a=255):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5)) + (a,)


def canvas(name):
    return Image.new("RGBA", FRAMES[name][2:], (0, 0, 0, 0))


def rect(img, x0, y0, x1, y1, colour):
    """Inclusive corners, clipped."""
    for y in range(max(0, y0), min(img.height, y1 + 1)):
        for x in range(max(0, x0), min(img.width, x1 + 1)):
            img.putpixel((x, y), rgb(colour))


def dots(img, pts, colour):
    for x, y in pts:
        if 0 <= x < img.width and 0 <= y < img.height:
            img.putpixel((x, y), rgb(colour))


def line(img, x0, y0, x1, y1, colour):
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    dots(img, [(round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n)) for i in range(n + 1)], colour)


def hash01(x, y, s=0):
    h = (x * 374761393 + y * 668265263 + s * 2147483647) & 0xffffffff
    h = ((h ^ (h >> 13)) * 1274126177) & 0xffffffff
    return ((h ^ (h >> 16)) & 0xffff) / 65536.0


def concrete_rim(img, y0):
    """The square kerb a hatch sits in: lit from above, a dark front face."""
    rect(img, 3, y0, 28, 30, N[1])
    rect(img, 4, y0 + 1, 27, 28, N[4])
    rect(img, 4, y0 + 1, 27, y0 + 1, N[5])
    rect(img, 4, 28, 27, 29, N[2])
    for x in range(4, 28):
        for y in range(y0 + 2, 28):
            if hash01(x, y) < 0.10:
                dots(img, [(x, y)], N[3])
    # Grass creeping over it.
    dots(img, [(3, 29), (4, 30), (4, 29), (5, 30), (26, 30), (27, 29), (28, 28), (28, 30), (3, 16), (4, 17)], GR[1])
    dots(img, [(3, 28), (5, 29), (27, 30), (28, 29), (3, 17)], GR[3])


def hatch_shut():
    img = canvas("HATCH_SHUT")
    concrete_rim(img, 6)
    rect(img, 6, 9, 25, 26, G[0])
    rect(img, 7, 10, 24, 25, G[6])
    rect(img, 7, 10, 24, 10, G[8])
    rect(img, 7, 10, 7, 25, G[7])
    rect(img, 7, 24, 24, 25, G[3])
    # Two pressed ribs, rivets, rust, hinges at the back, a ring handle.
    for y in (14, 18):
        rect(img, 10, y, 21, y, G[3])
        rect(img, 10, y + 1, 21, y + 1, G[7])
    dots(img, [(9, 12), (22, 12), (9, 22), (22, 22)], G[8])
    dots(img, [(11, 16), (12, 17), (19, 12), (20, 12), (20, 13), (12, 22), (8, 20)], BR[5])
    dots(img, [(12, 16), (19, 13), (13, 22), (8, 21)], BR[3])
    rect(img, 9, 8, 12, 10, G[2])
    rect(img, 19, 8, 22, 10, G[2])
    rect(img, 13, 21, 18, 21, G[0])
    dots(img, [(13, 22), (18, 22)], G[0])
    rect(img, 14, 22, 17, 22, N[6])
    return img


def hatch_open():
    """The shaft runs to row 26: the player sinks out of sight behind the
    front kerb there (Travel's kHatchRim)."""
    img = canvas("HATCH_OPEN")
    concrete_rim(img, 10)
    rect(img, 6, 13, 25, 26, N[0])
    rect(img, 7, 13, 24, 14, G[0])
    rect(img, 11, 15, 12, 26, G[3])
    rect(img, 19, 15, 20, 26, G[3])
    for i, y in enumerate((25, 21, 17)):
        rect(img, 13, y, 18, y, (G[7], G[6], G[3])[i])
    # The lid, stood up on its hinges at the back.
    rect(img, 6, 2, 25, 13, G[0])
    rect(img, 7, 3, 24, 12, G[3])
    rect(img, 7, 3, 24, 3, G[7])
    rect(img, 9, 6, 22, 6, G[2])
    rect(img, 9, 9, 22, 9, G[2])
    dots(img, [(9, 11), (10, 11), (12, 5), (13, 5)], BR[3])
    # The stick that holds it: solid, foot on the front kerb, head on the lid.
    for y in range(5, 29):
        x = round(23 + 3 * (y - 5) / 23)
        dots(img, [(x - 1, y)], BR[4])
        dots(img, [(x, y)], BR[3])
        dots(img, [(x + 1, y)], BR[1])
    dots(img, [(22, 5), (23, 5)], BR[6])
    rect(img, 25, 29, 27, 29, BR[0])
    return img


SNOW = ["#a6b7c6", "#bdd5de", "#d9d9da", "#dfe3ed"]  # shade to lit
WATER = ["#0f2b46", "#1d4a5e", "#2d6a80", "#4c93a8", "#8fc7d2"]


def drift(img, cx, cy, rx, ry, seed):
    """A heap of snow, lit from the top left, with a ragged foot."""
    for y in range(img.height):
        for x in range(img.width):
            dx, dy = (x - cx) / rx, (y - cy) / ry
            d = math.hypot(dx, dy) + (hash01(x // 2, y // 2, seed) - 0.5) * 0.12
            if d > 1:
                continue
            light = -0.45 * dx - 0.85 * dy + (hash01(x, y, seed) - 0.5) * 0.25
            dots(img, [(x, y)], SNOW[3 if light > 0.25 else 2 if light > -0.15 else 1 if light > -0.6 else 0])


def hatch_snowed():
    """Only a corner of the kerb shows, so it can still be recognised."""
    img = hatch_shut()
    drift(img, 14, 17, 14.5, 12, 1)
    drift(img, 21, 21, 10.5, 8, 2)
    return img


def vent_snowed():
    img = vent(False)
    drift(img, 8, 26, 8.5, 9, 3)
    drift(img, 8, 3, 7, 3, 4)
    return img


def pool(name):
    """Meltwater, darker in the middle, with a broken line of light round it."""
    img = canvas(name)
    cx, cy = img.width / 2 - 0.5, img.height / 2 - 0.5
    for y in range(img.height):
        for x in range(img.width):
            dx, dy = (x - cx) / cx, (y - cy) / (cy * 0.86)
            a = math.atan2(dy, dx)
            d = math.hypot(dx, dy) + 0.06 * math.sin(3 * a + 1) + 0.04 * math.sin(7 * a)
            if d > 0.96:
                continue
            c = WATER[3] if d > 0.88 else WATER[2] if d > 0.6 + 0.1 * hash01(x // 3, y) else WATER[1]
            if d < 0.85 and y % 7 == 3 and hash01(x // 5, y) < 0.22:
                c = WATER[3]
            dots(img, [(x, y)], c)
    return img


def hatch_flooded():
    """The hatch as a dark shape on the bottom."""
    img = pool("HATCH_FLOODED")
    rect(img, 20, 23, 43, 44, WATER[0])
    rect(img, 22, 25, 41, 42, WATER[1])
    for y in (30, 34):
        rect(img, 26, y, 37, y, WATER[0])
    for y in (27, 38):  # light on the water over it
        rect(img, 24 + y % 5, y, 31 + y % 5, y, WATER[3])
    return img


def vent_flooded():
    """Standing in it to the knee."""
    img = vent(False)
    rect(img, 0, 25, 15, 31, WATER[1])
    rect(img, 1, 25, 14, 25, WATER[4])
    rect(img, 4, 28, 9, 28, WATER[3])
    return img


def sinkhole(is_open):
    img = canvas("SINKHOLE_OPEN" if is_open else "SINKHOLE_SHUT")
    cx, cy = 23.5, 24.0
    WALL = 9

    def edge(x, y):
        """Distance from the middle, bent so that a circle comes out ragged."""
        dx, dy = x - cx, (y - cy) * 1.18
        a = math.atan2(dy, dx)
        return math.hypot(dx, dy) + 1.3 * math.sin(3 * a + 0.7) + 0.9 * math.sin(5 * a + 2.1) + 0.6 * math.sin(9 * a)

    for y in range(48):
        for x in range(48):
            d = edge(x, y) + (hash01(x, y) - 0.5) * 1.4
            if is_open:
                # Crumbling turf, then the wall, then dark. Looking down at a
                # hole, you see its far wall for WALL px below the edge: every
                # pixel whose edge is that close above it. That runs out at
                # the sides by itself, where the edge turns away.
                if d > 22:
                    continue
                if d > 20:
                    c = Y[3] if hash01(x, y, 3) < 0.6 else GR[1]
                elif d > 18:
                    c = Y[1]
                else:
                    down = next((k for k in range(1, WALL + 1) if edge(x, y - k) > 18), WALL + 1)
                    if down <= WALL:
                        down += round((hash01(x, y, 7) - 0.5) * 1.6)
                    c = BR[2] if down <= 3 else BR[1] if down <= 6 else BR[0] if down <= WALL else N[0]
            else:
                if d > 21:
                    continue
                c = Y[4] if d > 19 else Y[3] if d > 14 else Y[2] if d > 7 else Y[1]
                if d > 19 and hash01(x, y, 5) < 0.45:
                    continue
            img.putpixel((x, y), rgb(c))
    if not is_open:
        # Cracks running in from the edge, and a dark one round the middle.
        for k in range(7):
            a = k * 2 * math.pi / 7 + 0.35
            r0 = 19 - 3 * hash01(k, 1)
            px, py = cx + r0 * math.cos(a), cy + r0 * 0.85 * math.sin(a)
            for s in range(1, 5):
                r1 = r0 * (1 - s / 5.0)
                b = a + (hash01(k, s, 9) - 0.5) * 0.5
                qx, qy = cx + r1 * math.cos(b), cy + r1 * 0.85 * math.sin(b)
                line(img, round(px), round(py), round(qx), round(qy), BR[0])
                px, py = qx, qy
        for i in range(48):
            a = i * 2 * math.pi / 48
            if hash01(i, 4) < 0.6:
                dots(img, [(round(cx + 9 * math.cos(a)), round(cy + 7.5 * math.sin(a)))], BR[0])
    return img


def pipe(img, x0, x1, y0, y1):
    """An upright metal duct: dark edges, a highlight left of the middle."""
    shades = {0: G[0], 1: G[3], 2: G[7], 3: G[8], 4: G[8], 5: G[7]}
    w = x1 - x0
    for x in range(x0, x1 + 1):
        i = x - x0
        c = G[0] if i in (0, w) else shades.get(i, G[6] if i < w - 2 else G[3])
        rect(img, x, y0, x, y1, c)


def vent(is_open):
    """A pipe out of the ground with a grille in its front. The opening is
    rows 13-29 (Travel's kVentSill), wide enough to climb into."""
    img = canvas("VENT_OPEN" if is_open else "VENT_SHUT")
    pipe(img, 1, 14, 7, 30)
    rect(img, 1, 31, 14, 31, G[0])
    rect(img, 0, 1, 15, 7, G[0])         # rain cap
    rect(img, 1, 2, 14, 6, G[6])
    rect(img, 1, 2, 14, 2, G[8])
    rect(img, 1, 5, 14, 6, G[3])
    rect(img, 1, 10, 14, 10, G[0])       # the seam the cap is bolted on at
    if is_open:
        rect(img, 2, 13, 13, 29, N[0])
        rect(img, 2, 13, 13, 13, G[0])
        # The cover, dropped against the foot.
        rect(img, 8, 25, 15, 31, G[0])
        rect(img, 9, 26, 14, 30, G[6])
        for y in (27, 29):
            rect(img, 9, y, 14, y, G[2])
    else:
        rect(img, 2, 13, 13, 29, G[0])
        for y in range(14, 29, 2):
            rect(img, 3, y, 12, y, G[7])
            rect(img, 3, y + 1, 12, y + 1, G[2])
        dots(img, [(2, 13), (13, 13), (2, 29), (13, 29)], N[6])  # the bolts
    # Weather: rust under the cap and seam, moss on top, grass and a stone
    # or two at the foot, in the overworld's own greens and greys.
    dots(img, [(3, 8), (3, 9), (11, 8), (12, 11), (12, 12), (4, 6), (5, 6)], BR[5])
    dots(img, [(3, 11), (11, 9), (6, 6)], BR[3])
    dots(img, [(9, 1), (10, 1), (11, 1), (12, 1), (10, 2), (12, 2), (13, 2)], GR[3])
    dots(img, [(11, 2), (12, 3), (13, 1)], GR[1])
    dots(img, [(0, 31), (0, 30), (1, 30), (2, 31), (4, 31), (5, 31), (5, 30)], GR[1])
    dots(img, [(1, 31), (1, 29), (4, 30)], GR[3])
    if not is_open:
        rect(img, 11, 29, 15, 31, G[0])  # a stone
        rect(img, 12, 29, 14, 30, N[5])
        dots(img, [(12, 29), (13, 29)], N[6])
        dots(img, [(14, 30)], N[3])
    return img


def duct():
    """The maze end of a vent: down the wall, open at the bottom."""
    img = canvas("DUCT")
    pipe(img, 1, 14, 0, 46)
    for y in (10, 27):
        rect(img, 0, y, 15, y + 2, G[0])
        rect(img, 1, y + 1, 14, y + 1, G[7])
    rect(img, 2, 31, 13, 45, N[0])
    rect(img, 2, 31, 13, 32, G[0])
    for y in (36, 40, 44):               # footholds
        rect(img, 5, y, 10, y, G[3])
    rect(img, 1, 47, 14, 47, G[0])
    return img


def ladder():
    """Leans on the wallpaper: 32 rows of wall, then its feet 3 rows out on
    the floor. The gaps are open and it throws a shadow, so the paper shows
    through and behind it."""
    img = canvas("LADDER")
    shade = rgb(Y[0], 90)
    # The shadow: one column, tight against the right of each rail.
    for y in range(0, 33):
        for x in (5, 14):
            img.putpixel((x, y), shade)
    for y in range(3, 33, 5):
        for x in range(5, 13):
            if y + 2 < 33:
                img.putpixel((x, y + 2), shade)
    for y in range(3, 33, 5):            # rungs
        rect(img, 5, y, 11, y, BR[6])
        rect(img, 5, y + 1, 11, y + 1, BR[2])
    for x in (2, 11):                    # rails
        rect(img, x, 0, x, 34, BR[4])
        rect(img, x + 1, 0, x + 1, 34, BR[3])
        rect(img, x + 2, 0, x + 2, 34, BR[1])
        rect(img, x, 35, x + 2, 35, BR[0])
        for y in range(3, 33, 5):
            dots(img, [(x + 1, y)], BR[7])
    return img


def stick():
    img = canvas("STICK")
    for off, c in ((1, BR[0]), (-1, BR[4]), (0, BR[3])):
        line(img, 2, 13 + off, 12, 4 + off, c)
    line(img, 7, 9, 5, 5, BR[3])
    line(img, 6, 9, 4, 5, BR[0])
    line(img, 10, 6, 14, 7, BR[3])
    dots(img, [(13, 3), (12, 3), (13, 4)], BR[6])
    return img


def capstone():
    """One boulder as wide as the lift, bigger than any in the pack: flat
    facets in the pack boulders' colours, lit from the upper left."""
    img = Image.new("RGBA", (60, 40), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    light, mid, olive, dark, edge = N[4], N[3], Y[3], BR[0], BR[0]
    outline = [(3, 39), (2, 24), (7, 13), (17, 4), (29, 1), (41, 3), (51, 11), (57, 23), (57, 39)]
    d.polygon(outline, fill=rgb(mid))
    for pts, colour in [
            ([(41, 3), (51, 11), (57, 23), (57, 39), (42, 39), (45, 24), (38, 12)], dark),
            ([(38, 12), (45, 24), (42, 39), (31, 39), (34, 25)], Y[1]),
            ([(29, 1), (41, 3), (38, 12), (26, 10)], N[5]),
            ([(17, 4), (29, 1), (26, 10), (13, 16)], light),
            ([(7, 13), (17, 4), (13, 16), (4, 26), (2, 24)], light),
            ([(13, 16), (26, 10), (38, 12), (34, 25), (18, 27)], mid),
            ([(2, 24), (4, 26), (13, 16), (18, 27), (14, 39), (3, 39)], N[4]),
            ([(18, 27), (34, 25), (31, 39), (14, 39)], olive)]:
        d.polygon(pts, fill=rgb(colour))
    d.line(outline, fill=rgb(edge))
    return img


def lift(packs, mound):
    """The portal from the pack, between concrete posts. On the surface it is
    let into a crag of the overworld's own boulders."""
    src = Image.open(os.path.join(packs, "Backrooms Lvl1 {Tileset}/BCKRMlvl1_Elevator_set.png")).convert("RGBA")
    portal = Image.new("RGBA", (48, 64), (0, 0, 0, 0))
    rect(portal, 0, 15, 47, 63, N[1])
    rect(portal, 1, 15, 46, 62, N[4])
    for y in range(15, 63):
        for x in range(1, 47):
            if hash01(x, y, 2) < 0.08:
                dots(portal, [(x, y)], N[3])
    portal.alpha_composite(src.crop((12, 15, 52, 64)), (4, 15))
    if not mound:
        return portal

    img = canvas("LIFT_MOUND")
    rocks = Image.open(os.path.join(packs, "Pixel Crawler - Free Pack 2.11/Pixel Crawler - Free Pack/"
                                    "Environment/Props/Static/Rocks.png")).convert("RGBA")
    tall = rocks.crop((98, 19, 126, 62))
    # Back to front: one big boulder over the lift, then a stack up each side.
    img.alpha_composite(capstone(), (10, 0))
    for x, y in [(1, 18), (52, 17), (0, 37), (52, 37)]:
        img.alpha_composite(tall, (x, y))
    img.alpha_composite(portal, (16, 16))
    # A concrete lintel over it.
    rect(img, 16, 28, 63, 32, N[1])
    rect(img, 17, 29, 62, 31, N[5])
    rect(img, 17, 29, 62, 29, N[6])
    return img


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--packs", default=os.path.join(ROOT, "../Asset packs"))
    args = ap.parse_args()

    sheet = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    lvl1 = os.path.join(args.packs, "Backrooms Lvl1 {Tileset}")
    items = os.path.join(args.packs, "Backrooms Items/sprites")
    elevator = Image.open(os.path.join(lvl1, "BCKRMlvl1_Elevator_set.png")).convert("RGBA")
    art = {
        "STICK": stick(),
        "SCREWDRIVER": Image.open(os.path.join(items, "screwdriver.png")).convert("RGBA"),
        "SCREWDRIVER_GROUND": Image.open(os.path.join(items, "screwdriver_ground.png")).convert("RGBA"),
        "HATCH_SHUT": hatch_shut(),
        "HATCH_OPEN": hatch_open(),
        "SINKHOLE_SHUT": sinkhole(False),
        "SINKHOLE_OPEN": sinkhole(True),
        "VENT_SHUT": vent(False),
        "VENT_OPEN": vent(True),
        "HATCH_SNOWED": hatch_snowed(),
        "VENT_SNOWED": vent_snowed(),
        "VENT_FLOODED": vent_flooded(),
        "HATCH_FLOODED": hatch_flooded(),
        "VENT_POOL": pool("VENT_POOL"),
        "LADDER": ladder(),
        "DUCT": duct(),
        "LIFT_MOUND": lift(args.packs, True),
        "LIFT_PORTAL": lift(args.packs, False),
        "LIFT_DOOR_L": elevator.crop((80, 64, 96, 96)),
        "LIFT_DOOR_R": elevator.crop((97, 64, 113, 96)),
    }
    for name, (x, y, w, h) in FRAMES.items():
        assert art[name].size == (w, h), (name, art[name].size)
        sheet.paste(art[name], (x, y))
    pal_rgb, pal_lab = load_palette(os.path.join(ROOT, "assets/palette.json"))
    out = quantize(sheet, pal_rgb, pal_lab)
    out = out if isinstance(out, Image.Image) else Image.fromarray(out)
    path = os.path.join(ROOT, "assets/entrances.png")
    out.save(path)
    print("wrote", path, out.size)


if __name__ == "__main__":
    main()
