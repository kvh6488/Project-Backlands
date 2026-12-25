#!/usr/bin/env python3
"""Build assets/entrances.png: both ends of every maze entrance, plus the two
items that open them.

Usage:
    python tools/build_entrances_sheet.py [--packs "../Asset packs"]

From the packs: the lift (portal and sliding doors) and the ladder are from
Backrooms Lvl1, the screwdriver from Backrooms Items. No pack has a hatch, a
sinkhole, a ventilation stack or a plain stick, so those are drawn here, in
master-palette colours, at 16 art px per cell like everything else.

The frame rectangles are in FRAMES below; src/render/entrance_sprites.hpp
holds the same numbers. Everything is quantized to the palette on the way out.

Requires numpy and Pillow. Deterministic.
"""
import argparse
import math
import os

from PIL import Image

from quantize import ROOT, load_palette, quantize

SIZE = (288, 128)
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
    "LADDER": (0, 80, 16, 48),
    "DUCT": (16, 80, 16, 48),
    "LIFT_HOUSE": (160, 16, 48, 64),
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
    rect(img, 1, y0, 30, 30, N[1])
    rect(img, 2, y0 + 1, 29, 27, N[4])
    rect(img, 2, y0 + 1, 29, y0 + 1, N[5])
    rect(img, 2, 28, 29, 29, N[2])
    for x in range(2, 30):
        for y in range(y0 + 2, 28):
            if hash01(x, y) < 0.10:
                dots(img, [(x, y)], N[3])
    # Grass creeping over it.
    dots(img, [(1, 29), (2, 30), (2, 29), (3, 30), (28, 30), (29, 29), (30, 28), (30, 30), (1, 14), (2, 15)], GR[1])
    dots(img, [(1, 28), (3, 29), (29, 30), (30, 29), (1, 15)], GR[3])


def hatch_shut():
    img = canvas("HATCH_SHUT")
    concrete_rim(img, 2)
    rect(img, 5, 5, 26, 25, G[0])
    rect(img, 6, 6, 25, 24, G[6])
    rect(img, 6, 6, 25, 6, G[8])
    rect(img, 6, 6, 6, 24, G[7])
    rect(img, 6, 23, 25, 24, G[3])
    # Two pressed ribs, rivets, rust, hinges at the back, a ring handle.
    for y in (11, 17):
        rect(img, 9, y, 22, y, G[3])
        rect(img, 9, y + 1, 22, y + 1, G[7])
    dots(img, [(8, 8), (23, 8), (8, 21), (23, 21)], G[8])
    dots(img, [(10, 14), (11, 15), (20, 9), (21, 9), (21, 10), (12, 21), (13, 21), (7, 19)], BR[5])
    dots(img, [(11, 14), (20, 10), (13, 22), (7, 20)], BR[3])
    rect(img, 9, 4, 12, 6, G[2])
    rect(img, 19, 4, 22, 6, G[2])
    rect(img, 13, 20, 18, 20, G[0])
    dots(img, [(13, 21), (18, 21)], G[0])
    rect(img, 14, 21, 17, 21, N[6])
    return img


def hatch_open():
    img = canvas("HATCH_OPEN")
    concrete_rim(img, 8)
    # The shaft, with the first rungs catching the light.
    rect(img, 5, 11, 26, 26, N[0])
    rect(img, 6, 11, 25, 12, G[0])
    rect(img, 11, 13, 12, 26, G[3])
    rect(img, 19, 13, 20, 26, G[3])
    for i, y in enumerate((24, 20, 16)):
        rect(img, 13, y, 18, y, (G[7], G[6], G[3])[i])
    # The lid, stood up on its hinges at the back.
    rect(img, 5, 0, 26, 11, G[0])
    rect(img, 6, 1, 25, 10, G[3])
    rect(img, 6, 1, 25, 1, G[7])
    rect(img, 8, 4, 23, 4, G[2])
    rect(img, 8, 7, 23, 7, G[2])
    dots(img, [(9, 9), (10, 9), (21, 3), (22, 3)], BR[3])
    # The stick that holds it.
    line(img, 24, 25, 22, 5, BR[0])
    line(img, 23, 25, 21, 5, BR[7])
    line(img, 25, 25, 23, 5, BR[3])
    return img


def sinkhole(is_open):
    img = canvas("SINKHOLE_OPEN" if is_open else "SINKHOLE_SHUT")
    cx, cy = 23.5, 24.0
    for y in range(48):
        for x in range(48):
            dx, dy = x - cx, (y - cy) * 1.18
            a = math.atan2(dy, dx)
            r = math.hypot(dx, dy)
            wob = 1.3 * math.sin(3 * a + 0.7) + 0.9 * math.sin(5 * a + 2.1) + 0.6 * math.sin(9 * a)
            d = r + wob + (hash01(x, y) - 0.5) * 1.4
            if is_open:
                # Crumbling turf, a lit far wall under the top edge, then dark.
                if d > 22:
                    continue
                if d > 20:
                    c = Y[3] if hash01(x, y, 3) < 0.6 else GR[1]
                elif d > 18:
                    c = Y[1]
                else:
                    depth = (18 - d) + (0 if dy < 0 else 6)
                    far = dy < -4 and d > 9
                    c = BR[2] if far and depth < 3 else BR[1] if far and depth < 6 else \
                        BR[0] if far and depth < 9 else N[0]
                    if c == N[0] and d > 15 and dy < 6:
                        c = BR[0]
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
    img = canvas("VENT_OPEN" if is_open else "VENT_SHUT")
    rect(img, 1, 28, 14, 31, N[2])       # concrete foot
    rect(img, 1, 28, 14, 28, N[5])
    pipe(img, 2, 13, 8, 28)
    rect(img, 0, 2, 15, 7, G[0])         # rain cap
    rect(img, 1, 3, 14, 6, G[6])
    rect(img, 1, 3, 14, 3, G[8])
    rect(img, 1, 6, 14, 6, G[3])
    if is_open:
        rect(img, 4, 12, 11, 25, N[0])
        rect(img, 4, 12, 11, 12, G[0])
        # The cover, leaning against the foot.
        rect(img, 9, 23, 15, 31, G[0])
        rect(img, 10, 24, 14, 30, G[6])
        for y in (25, 27, 29):
            rect(img, 10, y, 14, y, G[2])
    else:
        rect(img, 4, 12, 11, 25, G[0])
        for y in range(13, 25, 2):
            rect(img, 5, y, 10, y, G[7])
            rect(img, 5, y + 1, 10, y + 1, G[2])
        dots(img, [(4, 12), (11, 12), (4, 25), (11, 25)], N[6])  # the bolts
    dots(img, [(3, 27), (12, 10), (12, 11), (3, 26)], BR[5])
    dots(img, [(0, 31), (1, 30), (14, 31), (15, 30), (15, 31)], GR[1])
    return img


def duct():
    """The maze end of a vent: down the wall, open at the bottom."""
    img = canvas("DUCT")
    pipe(img, 1, 14, 0, 46)
    for y in (10, 27):
        rect(img, 0, y, 15, y + 2, G[0])
        rect(img, 1, y + 1, 14, y + 1, G[7])
    rect(img, 3, 31, 12, 45, N[0])
    rect(img, 3, 31, 12, 32, G[0])
    for y in (36, 40, 44):               # footholds
        rect(img, 5, y, 10, y, G[3])
    rect(img, 1, 47, 14, 47, G[0])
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


def lift(packs, house):
    """The portal from the pack. On the surface it stands in a concrete box."""
    src = Image.open(os.path.join(packs, "Backrooms Lvl1 {Tileset}/BCKRMlvl1_Elevator_set.png")).convert("RGBA")
    img = canvas("LIFT_HOUSE" if house else "LIFT_PORTAL")
    if house:
        rect(img, 0, 6, 47, 63, N[1])
        rect(img, 1, 7, 46, 13, N[5])     # the roof, seen from above
        rect(img, 1, 7, 46, 7, N[6])
        rect(img, 1, 14, 46, 62, N[4])
        rect(img, 1, 14, 46, 14, N[2])
        for y in range(7, 63):
            for x in range(1, 47):
                if hash01(x, y, 2) < 0.08:
                    dots(img, [(x, y)], N[3] if y > 13 else N[4])
        dots(img, [(0, 63), (1, 62), (1, 63), (2, 63), (46, 63), (47, 62), (47, 61), (45, 63)], GR[1])
        dots(img, [(1, 61), (2, 62), (46, 62), (47, 63)], GR[3])
    img.alpha_composite(src.crop((12, 15, 52, 64)), (4, 15))
    return img


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--packs", default=os.path.join(ROOT, "../Asset packs"))
    args = ap.parse_args()

    sheet = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    lvl1 = os.path.join(args.packs, "Backrooms Lvl1 {Tileset}")
    items = os.path.join(args.packs, "Backrooms Items/sprites")
    elevator = Image.open(os.path.join(lvl1, "BCKRMlvl1_Elevator_set.png")).convert("RGBA")
    props = Image.open(os.path.join(lvl1, "BCKRMlv1_Prop_set.png")).convert("RGBA")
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
        "LADDER": props.crop((112, 0, 128, 48)),
        "DUCT": duct(),
        "LIFT_HOUSE": lift(args.packs, True),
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
