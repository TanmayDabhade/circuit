#!/usr/bin/env python3
"""Builds the 3D model of the F-22A in three levels of detail, and prints its moving parts for aircraft.cfg.

usage: python3 tools/make_f22a.py FOLDER

Outlines were measured on two public drawings and fitted to the published length, span and height; docs/reference/F22A.md has
the sources and says what is estimated. Needs nothing beyond Python 3 and takes about a second.
"""

import math
import sys

import airframe as af
from airframe import Shape, Sheet, Wing, add, box, curve, line, mix, plain, rod, spread, sub, turn_about, turn_to, turned, unit

ORIGIN_S = 11.2  # Metres behind the nose tip: a little ahead of the main wheels.
LENGTH, HALF_SPAN, HEIGHT = 18.92, 6.78, 5.08


def at(w, y, s):
    return (w, y, s - ORIGIN_S)


# --- Outlines: s, then half width w or height y -----------------------------------------------------------------------

fore_top = curve([(0, 1.61), (0.285, 1.78), (1.98, 2.23), (2.6, 2.40), (4.2, 2.72), (5.6, 2.90), (6.4, 2.92), (7.6, 2.60)])
fore_edge_w = curve([(0, 0.0), (0.57, 0.28), (1.39, 0.52), (1.97, 0.68), (3.2, 0.82), (4.73, 0.93), (6.0, 0.92), (7.6, 0.78)])
fore_edge_y = curve([(0, 1.61), (2.7, 1.73), (4.83, 1.92), (7.6, 1.92)])
fore_low = curve([(0, 1.61), (0.285, 1.45), (1.34, 1.19), (2.77, 1.04), (5.8, 0.98), (7.6, 0.95)])

main_top = curve([(4.7, 2.0), (5.6, 2.16), (6.5, 2.50), (7.5, 2.65), (9.4, 2.58), (13.4, 2.50), (15.0, 2.34), (15.6, 2.22)])
main_edge_w = curve([(4.7, 1.80), (5.65, 1.88), (8.45, 2.16), (12.0, 2.20), (14.4, 2.14), (15.6, 2.0)])
main_edge_y = curve([(4.7, 1.92), (5.6, 1.90), (8.45, 1.93), (13.4, 1.80), (15.6, 1.82)])
main_low_w = curve([(4.7, 1.17), (6.3, 1.19), (10.0, 1.20), (13.0, 1.25), (15.6, 1.36)])
main_low_y = curve([(5.0, 0.96), (6.3, 0.93), (7.5, 0.89), (10.6, 0.93), (13.0, 1.0), (14.3, 1.11), (15.6, 1.28)])
main_inner_top = line([(5.0, 0.78), (5.9, 0.66), (7.0, 0.0)])
main_inner_low = line([(5.0, 0.62), (6.2, 0.50), (7.5, 0.0)])
# Height between edge (0) and top (1) at a part of the half width, from the front view.
crown = curve([(0.0, 1.0), (0.12, 0.985), (0.27, 0.90), (0.60, 0.66), (0.88, 0.30), (1.0, 0.0)])

WING_LE = [(1.8, 8.10), (6.45, 12.34), (6.78, 12.72)]
WING_TE = [(1.8, 15.94), (3.0, 15.54), (5.95, 14.54), (6.78, 13.78)]
WING_FLAP_LINE = [(1.8, 14.72), (2.98, 14.32), (5.95, 13.82)]
WING_SLAT_LINE = [(2.5, 9.24), (6.45, 12.80), (6.78, 13.10)]
STAB_LE = [(1.99, 16.74), (2.96, 15.86), (4.42, 17.16)]
STAB_TE = [(1.99, 18.15), (2.86, 18.90), (4.42, 18.43)]
FIN_ROOT, FIN_TIP = (1.60, 2.13), (2.90, 5.08)  # w, y.
FIN_LE = [(0.0, 13.2), (3.22, 14.6)]
FIN_TE = [(0.0, 17.35), (3.22, 15.8)]
RUDDER_LINE = [(0.0, 16.42), (3.22, 15.05)]

# Doors: (w, s) from below, (s, y) from the side. Counter-clockwise there.
NOSE_DOOR = [(0.0, 4.12), (0.25, 4.26), (0.25, 5.88), (0.0, 6.02)]
MAIN_BAY = [[(w0, 6.95), (w1, 6.95), (w1, 10.85), (w0, 10.85)] for w0, w1 in ((0.035, 0.52), (0.52, 1.02))]
MAIN_DOOR = [(10.42, 1.02), (12.45, 1.02), (12.68, 1.35), (12.5, 1.72), (10.6, 1.72), (10.42, 1.4)]
SIDE_BAY = [[(6.98, y0), (10.28, y0), (10.28, y1), (6.98, y1)] for y0, y1 in ((1.40, 1.72), (1.05, 1.40))]

wing_y = line([(1.8, 1.92), (6.78, 1.62)])


def nose_section(s, count):
    """Right half, from the top over the edge to the bottom."""
    top, w, y, low = fore_top(s), fore_edge_w(s), fore_edge_y(s), fore_low(s)
    points = []
    for i in range(count + 1):
        t = math.sin(math.pi / 2 * i / count)
        points.append(at(w * t, y + (top - y) * (1 - t**1.8), s))
    for i in range(1, count + 1):
        t = math.cos(math.pi / 2 * i / count)
        points.append(at(w * t, y + (low - y) * (1 - t**2.0), s))
    return points


def lip(w, y):
    """Where the skin around the air inlet begins: a plane that leans back and out."""
    return 6.72 + 0.785 * w - 1.341 * y


def main_section(part, end, count):
    """Right half behind the inlet lip (part 0) as far as `end` (part 1), from inside top to inside bottom."""

    def s_of(w, y):
        front = lip(w, y)
        return front + (end - front) * part

    points = []
    rough = 5.7 + (end - 5.7) * part

    def place(make):
        s = rough
        for _ in range(4):  # The outline depends on s, and s on the outline.
            w, y = make(s)
            s = s_of(w, y)
        points.append(at(w, y, s))

    for i in range(count + 1):

        def top(s, i=i):
            inner, edge = main_inner_top(s), main_edge_w(s)
            w = inner + (edge - inner) * i / count
            y = main_edge_y(s)
            return w, y + (main_top(s) - y) * crown(w / edge)

        place(top)
    for i in range(1, 4):
        place(
            lambda s, i=i: (
                main_edge_w(s) + (main_low_w(s) - main_edge_w(s)) * i / 3,
                main_edge_y(s) + (main_low_y(s) - main_edge_y(s)) * i / 3,
            )
        )
    for i in range(1, 4):
        place(lambda s, i=i: (main_low_w(s) + (main_inner_low(s) - main_low_w(s)) * i / 3, main_low_y(s) - 0.012 * i))
    return points


# --- Paint --------------------------------------------------------------------------------------------------------------

COLORS = {
    "grey": (118, 125, 131),
    "dark": (86, 92, 99),
    "edge": (140, 147, 152),
    "nose": (104, 110, 117),
    "line": (94, 100, 106),
    "seam": (72, 77, 83),
    "mark": (62, 67, 73),
    "pale": (128, 135, 141),
    "worn": (111, 118, 124),
    "black": (24, 25, 27),
}
PATCHES = [  # Plan view, right half: (w, s).
    [(-0.6, 5.9), (0.9, 6.3), (1.5, 7.6), (0.7, 9.0), (-0.5, 8.6), (-1.0, 7.2)],
    [(2.6, 9.7), (3.9, 10.4), (4.3, 11.8), (3.4, 13.2), (2.0, 12.6), (1.7, 10.9)],
    [(0.1, 12.0), (1.2, 11.5), (1.7, 13.0), (1.1, 14.8), (0.0, 15.4)],
    [(5.0, 12.2), (6.0, 12.7), (6.1, 13.9), (5.1, 14.5), (4.6, 13.4)],
    [(2.8, 16.6), (3.9, 17.1), (3.6, 18.4), (2.5, 18.2)],
]


def plan(sheet, under):
    sides = (1,) if under else (1, -1)
    outline = [(-7.2, -0.2), (7.2, -0.2), (7.2, 19.2), (-7.2, 19.2)]
    sheet.fill(outline, "grey")
    both = lambda points: [[(side * w, s) for w, s in points] for side in sides]
    for patch in PATCHES:
        for one in both(patch):
            sheet.fill(one, "dark")
    for one in both([(0.0, -0.1), (0.8, -0.1), (0.8, 1.45), (0.35, 1.38), (0.0, 1.45)]):
        sheet.fill(one, "nose")
    # Lighter strips of radar-absorbing material along the edges.
    strip = 0.20
    for edge in (WING_LE[:2], [(3.0, 15.54), (5.95, 14.54), (6.78, 13.78)], STAB_LE, STAB_TE):
        for one in both(edge):
            sheet.stroke(one, 2 * strip, "edge")
    for one in both([(6.78, 12.6), (6.78, 13.9)]):
        sheet.stroke(one, 0.3, "edge")
    thin, wide = 0.012, 0.022
    for one in both([(0.0, 1.45), (0.35, 1.38), (0.62, 1.52)]):
        sheet.stroke(one, wide, "seam")
    if under:
        for s in (6.55, 11.5, 13.2):
            sheet.saw((0.0, s), (1.2, s), 0.16, thin, "line")
        for w in (0.36, 1.16):
            sheet.stroke([(w, 11.6), (w, 15.4)], thin, "line")
        for outline in (NOSE_DOOR, MAIN_BAY[0], MAIN_BAY[1]):
            sheet.stroke(outline, wide, "seam", closed=True)
    else:
        for s in (6.6, 7.4, 9.3, 10.5, 11.85):
            for side in sides:
                sheet.saw((side * 0.30, s), (side * 1.35, s), 0.16, thin, "line")
        for w in (0.30, 1.38, 1.78):
            for one in both([(w, 6.6), (w, 15.2)]):
                sheet.stroke(one, thin, "line")
        for one in both([(0.42, 9.62), (1.05, 9.62), (1.05, 10.26), (0.42, 10.26)]):  # Air outlets.
            sheet.stroke(one, thin, "seam", closed=True)
        for side in sides:
            for i in range(4):
                s = 9.72 + 0.15 * i
                sheet.saw((side * 0.46, s), (side * 1.02, s), 0.08, 0.05, "black")
        for one in both([(0.42, 6.72), (0.86, 6.72), (0.86, 7.26), (0.42, 7.26)]):
            sheet.fill(one, "black")
        for one in both([(1.45, 5.95), (1.62, 5.95), (1.82, 6.42), (1.65, 6.42)]):
            sheet.fill(one, "seam")
        diamond = lambda w, s, r: [(w, s - r), (w + r, s), (w, s + r), (w - r, s)]
        for s in (2.15, 8.05, 10.75):
            sheet.stroke(diamond(0.0, s, 0.11), thin, "seam", closed=True)
        # In-flight refuelling doors on the spine.
        sheet.stroke([(0.0, 9.4), (0.24, 9.55), (0.24, 10.05), (0.0, 10.25), (-0.24, 10.05), (-0.24, 9.55)], thin, "seam", True)
        sheet.stroke([(0.0, 9.4), (0.0, 10.25)], thin, "seam")
    leading, trailing = line(WING_LE), line(WING_TE)
    for part in (0.32, 0.62):
        for one in both([(w, leading(w) + (trailing(w) - leading(w)) * part) for w in (2.6, 6.2)]):
            sheet.stroke(one, thin, "line")
    # The gaps in front of the flaps, and between them.
    for one in both(WING_SLAT_LINE) + both(WING_FLAP_LINE[1:]):
        sheet.stroke(one, wide, "seam")
    for w in (2.98, 4.5, 5.95):
        for one in both([(w, line(WING_FLAP_LINE)(w)), (w, trailing(w))]):
            sheet.stroke(one, wide, "seam")
    for w in (3.3, 4.5):
        for one in both([(w, line(WING_SLAT_LINE)(w)), (w, line(WING_FLAP_LINE)(w))]):
            sheet.stroke(one, thin, "line")
    # Dust and wear: short streaks in the wind, the same ones each time.
    seed = 7
    for _ in range(420):
        seed = (seed * 1103515245 + 12345) % 2**31
        w = (seed % 10007) / 10007 * 13.4 - 6.7
        seed = (seed * 1103515245 + 12345) % 2**31
        s = 5.0 + (seed % 10007) / 10007 * 13.0
        if (seed >> 8) % 3 == 0:
            sheet.stroke([(w, s), (w, s + 0.15 + (seed >> 12) % 40 / 100)], 0.008, "worn")
    if not under:
        sheet.star((-4.55, 12.95), 0.42, "mark", "pale")
        sheet.text((3.95, 12.75), 0.55, "USAF", "mark")


def profile(sheet, left):
    """The side view. On the right side the nose points to the right, so that letters read forwards."""
    along = (lambda s: s) if left else (lambda s: -s)
    place = lambda s, y: (along(s), -y)
    sheet.fill([place(s, y) for s, y in ((-0.5, 0), (19.4, 0), (19.4, 5.4), (-0.5, 5.4))], "grey")
    for patch in (
        [(5.9, 2.9), (7.4, 2.8), (8.2, 2.1), (7.2, 1.3), (6.0, 1.7)],
        [(12.0, 2.6), (13.4, 2.5), (14.6, 1.7), (13.4, 1.0), (12.2, 1.2)],
        [(14.2, 2.2), (15.9, 2.3), (16.0, 3.4), (15.0, 3.9), (14.1, 3.0)],
    ):
        sheet.fill([place(*p) for p in patch], "dark")
    sheet.fill([place(*p) for p in ((-0.1, 1.2), (1.38, 1.1), (1.5, 1.5), (1.36, 1.8), (1.45, 2.3), (-0.1, 2.3))], "nose")
    sheet.stroke([place(1.38, 1.1), place(1.5, 1.5), place(1.36, 1.8), place(1.45, 2.3)], 0.022, "seam")
    fin = lambda h, s: (s, FIN_ROOT[1] + (FIN_TIP[1] - FIN_ROOT[1]) * h / 3.22)
    for edge in (FIN_LE, FIN_TE):
        sheet.stroke([place(*fin(h, s)) for h, s in edge], 0.34, "edge")
    sheet.stroke([place(14.5, 5.08), place(15.9, 5.08)], 0.22, "edge")
    for s in (2.9, 5.35):
        sheet.stroke([place(s, 1.75), place(s + 0.12, 1.1)], 0.012, "line")
    sheet.stroke([place(1.5, 1.52), place(4.9, 1.72)], 0.012, "line")
    for s in (13.0, 13.9, 14.8):
        sheet.stroke([place(s, 1.85), place(s + 0.2, 1.05)], 0.012, "line")
    sheet.fill([place(*p) for p in ((4.0, 1.56), (4.28, 1.56), (4.28, 1.62), (4.0, 1.62))], "pale")  # Formation light.
    for outline in (MAIN_DOOR, *SIDE_BAY):
        sheet.stroke([place(*p) for p in outline], 0.022, "seam", closed=True)
    sheet.stroke([place(*fin(h, s)) for h, s in RUDDER_LINE], 0.022, "seam")
    sheet.star(place(8.3, 2.12), 0.17, "mark", "pale")
    right = (1.0, 0.0)
    start = 14.72 if left else 15.98
    sheet.text(place(start, 3.72), 0.46, "CR", "mark", right)
    sheet.text(place(start - (0.02 if left else -0.02), 3.12), 0.19, "AF 22", "mark", right)


def sheets(detail):
    scale = 106.0
    top = Sheet((2048, 1536), scale, (-0.15, -1536 / scale / 2), COLORS)
    # On paper the nose points left: u is s and v is w.
    turned_sheet = Turned(top)
    plan(turned_sheet, False)
    under = Sheet((2048, 768), scale, (-0.15, -0.1), COLORS)
    plan(Turned(under), True)
    left = Sheet((2048, 560), scale, (-0.15, -5.25), COLORS)
    profile(left, True)
    right = Sheet((2048, 560), scale, (-19.15, -5.25), COLORS)
    profile(right, False)
    found = {"top": top, "under": under, "left": left, "right": right}
    for _ in range(detail):
        found = {name: sheet.halved() for name, sheet in found.items()}
    s = lambda p: p[2] + ORIGIN_S
    return {
        "top": (found["top"], lambda p: (s(p), p[0])),
        "under": (found["under"], lambda p: (s(p), abs(p[0]))),
        "left": (found["left"], lambda p: (s(p), -p[1])),
        "right": (found["right"], lambda p: (-s(p), -p[1])),
    }


class Turned:
    """Draws in (w, s) on a sheet that has s to the right and w down. Seen from above with the nose to the left, the
    right wing is on the upper half: w grows downwards, so the picture is a mirror image that the model turns back."""

    def __init__(self, sheet):
        self.sheet = sheet

    def fill(self, points, color):
        self.sheet.fill([(s, w) for w, s in points], color)

    def stroke(self, points, width, color, closed=False):
        self.sheet.stroke([(s, w) for w, s in points], width, color, closed)

    def saw(self, start, end, tooth, width, color):
        self.sheet.saw(start[::-1], end[::-1], tooth, width, color)

    def text(self, place, height, text, color):
        # Read from behind: letters run to the right wing, their tops point forward.
        self.sheet.text(place[::-1], height, text, color, (0.0, 1.0), (1.0, 0.0))

    def star(self, centre, radius, dark, light):
        self.sheet.star(centre[::-1], radius, dark, light, (-1.0, 0.0))


MATERIALS = {
    "skin": plain((1.0, 1.0, 1.0), 0.0, 0.52),
    "metal": plain((0.42, 0.43, 0.44), 0.9, 0.35),
    "white": plain((0.62, 0.62, 0.60), 0.0, 0.5),
    "tyre": plain((0.022, 0.022, 0.024), 0.0, 0.9),
    "dark": plain((0.012, 0.012, 0.014), 0.0, 0.9),
    "duct": plain((0.10, 0.105, 0.11), 0.0, 0.7),
    "nozzle": plain((0.10, 0.10, 0.105), 0.35, 0.55),
    "hot": plain((0.040, 0.037, 0.035), 0.1, 0.8),
    "frame": plain((0.13, 0.145, 0.16), 0.0, 0.5),
    "red": plain((0.6, 0.02, 0.01), 0.0, 0.3),
    "green": plain((0.01, 0.42, 0.10), 0.0, 0.3),
    # Gold in the coating that keeps radar out.
    "glass": plain((0.30, 0.21, 0.09), 0.0, 0.10, 0.20, True),
}


FROM_ABOVE = lambda p: (p[0], p[2] + ORIGIN_S)
FROM_SIDE = lambda p: (p[2] + ORIGIN_S, p[1])


def canopy_outline():
    # Pointed in front and behind, straight sides.
    half = [(0.0, 2.62), (0.30, 3.05), (0.45, 3.55), (0.49, 4.2), (0.47, 4.85), (0.36, 5.3), (0.0, 5.62)]
    return half + [(-w, s) for w, s in half[-2:0:-1]]


def build(detail, report):
    fine = {0: 1.0, 1: 0.55, 2: 0.32}[detail]
    count = lambda n, least=1: max(round(n * fine), least)
    model = af.Model(MATERIALS, sheets(detail))
    fixed = Shape()
    parts = {}
    config = []

    # --- Fuselage
    stations = [0.0, 0.06, 0.16, 0.32, 0.6, 1.0, 1.5, 2.1] + spread(2.6, 7.6, count(16, 6))
    fore = Shape()
    fore.rings([nose_section(s, count(9, 4)) for s in stations], "skin")
    fore += fore.mirrored()

    end = 7.6
    rows = [main_section(i / count(7, 3), end, count(10, 4)) for i in range(count(7, 3) + 1)]
    body = Shape()
    body.rings(rows, "skin", closed=False)
    inner = [[row[-1], row[0]] for row in rows]
    body.rings(inner, "skin")
    aft = spread(end, 15.6, count(14, 5))

    def aft_section(s):
        points = []
        n = count(10, 4)
        edge, y = main_edge_w(s), main_edge_y(s)
        for i in range(n + 1):
            w = edge * i / n
            points.append(at(w, y + (main_top(s) - y) * crown(w / edge), s))
        for i in range(1, 4):
            points.append(at(edge + (main_low_w(s) - edge) * i / 3, y + (main_low_y(s) - y) * i / 3, s))
        for i in range(1, 4):
            points.append(at(main_low_w(s) * (1 - i / 3), main_low_y(s) - 0.012 * i, s))
        return points

    body.rings([aft_section(s) for s in aft], "skin")
    # The plate that the engines come out of.
    body.fan([at(0.0, 1.7, 15.6)] + aft_section(15.6)[::-1], "hot")

    # Air duct: from the lip inwards and up to the engine.
    ring = rows[0]
    middle = (1.13, 1.48)

    def duct(part):
        # As far as the front of the weapon bays.
        size = 0.955 - 0.25 * part
        return [
            (middle[0] + (x - middle[0]) * size, middle[1] + (y - middle[1]) * size, z + 0.02 + (6.93 - ORIGIN_S - z) * part)
            for x, y, z in ring
        ]

    rim = Shape()
    rim.rings([duct(0.0), [(x, y, z) for x, y, z in ring]], "frame", closed=True)
    body += rim
    tube = Shape()
    tube.rings([duct(p) for p in (0.0, 0.3, 0.65, 1.0)], "duct", closed=True)
    body += tube.reversed()
    back = duct(1.0)
    centre = tuple(sum(p[i] for p in back) / len(back) for i in range(3))
    for p, q in zip(back, back[1:] + back[:1]):
        body.triangle(centre, p, q, "dark")
        body.triangle(centre, q, p, "dark")

    # --- Doors, cut from the skin
    gear, bays = [], []

    def opening(skin, outlines, project, facing, inward, leaves, kind):
        """Cuts one hole for all `outlines` and gives it a room. Each leaf has a name, the two ends of its hinge and the
        angle to which it opens, right-handed about the first end to the second."""
        corners = [p for outline in outlines for p in outline]
        if len(outlines) > 1:
            (u0, v0), (u1, v1) = (tuple(pick(p[i] for p in corners) for i in (0, 1)) for pick in (min, max))
            corners = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
        cover = skin.cut(corners, project, facing)
        skin.triangles += cover.bay(inward, "white").triangles
        for outline, (name, hinge_a, hinge_b, open_deg) in zip(outlines, leaves):
            piece = cover.cut(outline, project, facing) if len(outlines) > 1 else cover
            plate = piece.thickened(0.03, "white")
            turn = turn_about(sub(hinge_b, hinge_a), math.radians(open_deg))
            if kind == "gear":  # The file shows the gear down and its doors open.
                plate = plate.mapped(lambda p, turn=turn, hinge=hinge_a: turned(p, turn, hinge))
                gear.append((name, hinge_a, (-turn[0], -turn[1], -turn[2], turn[3])))
            else:
                bays.append((name, hinge_a, turn))
            parts[name] = plate

    down, out = (0.0, -1.0, 0.0), unit((0.815, -0.58, 0.0))
    # Nose gear: two halves, hinged outside.
    half, start, stop = NOSE_DOOR[1][0], NOSE_DOOR[0][1], NOSE_DOOR[3][1]
    for side, name in ((1, "Door_Nose_R"), (-1, "Door_Nose_L")):
        outline = NOSE_DOOR if side > 0 else [(-w, s) for w, s in NOSE_DOOR[::-1]]
        leaf = (name, at(side * half, 1.0, start), at(side * half, 1.0, stop), side * 95.0)
        opening(fore, [outline], FROM_ABOVE, down, (0.0, 0.66, 0.0), [leaf], "gear")

    # Everything on the right is mirrored to the left: cut there, then copy.
    def on_side(y, s):
        low, high = main_low_y(s), main_edge_y(s)
        return at(main_low_w(s) + (main_edge_w(s) - main_low_w(s)) * (y - low) / (high - low), y, s)

    inwards = lambda depth: tuple(-depth * v for v in out)
    leaf = ("Door_Main_R", on_side(1.72, 10.6), on_side(1.72, 12.5), 80.0)
    opening(body, [MAIN_DOOR], FROM_SIDE, out, inwards(0.52), [leaf], "gear")
    # Weapon bays: two leaves each, hinged outside.
    upper, lower = SIDE_BAY[0][2][1], SIDE_BAY[1][0][1]
    leaves = [
        ("Bay_Side_Upper_R", on_side(upper, 6.98), on_side(upper, 10.28), 100.0),
        ("Bay_Side_Lower_R", on_side(lower, 6.98), on_side(lower, 10.28), -100.0),
    ]
    opening(body, SIDE_BAY, FROM_SIDE, out, inwards(0.57), leaves, "bay")
    under = main_low_y(8.9) - 0.03
    leaves = [
        ("Bay_Main_Inner_R", at(0.035, under, 6.95), at(0.035, under, 10.85), -92.0),
        ("Bay_Main_Outer_R", at(1.02, under, 6.95), at(1.02, under, 10.85), 100.0),
    ]
    opening(body, MAIN_BAY, FROM_ABOVE, down, (0.0, 0.58, 0.0), leaves, "bay")

    fixed.triangles += body.triangles + body.mirrored().triangles

    # --- Wings and tails
    wing = Wing(WING_LE, WING_TE, line([(1.8, 0.052), (6.78, 0.038)]), lambda h, s, up: at(h, wing_y(h) + up, s), detail)
    flat = Shape()
    flat += wing.panel(1.8, 2.5, None, WING_FLAP_LINE)
    flat += wing.panel(2.5, 5.95, WING_SLAT_LINE, WING_FLAP_LINE)
    flat += wing.panel(5.95, 6.78, WING_SLAT_LINE, None)
    flat += wing.panel(1.8, 2.98, WING_FLAP_LINE, None)
    fixed.triangles += flat.triangles + flat.mirrored().triangles
    gap = 0.001
    ahead = lambda points, by: [(h, s + by) for h, s in points]
    movers = {
        "Leading_Flap": wing.panel(2.5 + gap, 6.78, None, ahead(WING_SLAT_LINE, -gap)),
        "Flaperon": wing.panel(2.98 + gap, 4.5 - gap, ahead(WING_FLAP_LINE, gap), None),
        "Aileron": wing.panel(4.5 + gap, 5.95 - gap, ahead(WING_FLAP_LINE, gap), None),
    }
    stab = Wing(STAB_LE, STAB_TE, 0.05, lambda h, s, up: at(h, 2.0 + up, s), detail)
    movers["Stabilator"] = stab.panel(2.02, 4.42)
    fin_up = unit((FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1], 0.0))
    fin_out = (fin_up[1], -fin_up[0], 0.0)

    def on_fin(h, s, up):
        return add(add(at(FIN_ROOT[0], FIN_ROOT[1], s), fin_up, h), fin_out, up)

    fin = Wing([(-0.25, 13.2 - 0.11)] + FIN_LE, [(-0.25, 17.35)] + FIN_TE, 0.045, on_fin, detail)
    upright = fin.panel(-0.25, 0.16)
    upright += fin.panel(0.16, 3.22, None, RUDDER_LINE)
    fixed.triangles += upright.triangles + upright.mirrored().triangles
    movers["Rudder"] = fin.panel(0.16 + gap, 3.22, ahead(RUDDER_LINE, gap), None)

    # --- Booms beside the engines, and the tail between them
    boom = Shape()
    rows = []
    for s, low, high in ((15.55, 1.30, 2.16), (16.3, 1.50, 2.12), (17.0, 1.72, 2.08), (17.5, 1.90, 2.05)):
        rows.append([at(1.22, high, s), at(1.95, high - 0.10, s), at(2.0, (low + high) / 2, s), at(1.7, low, s), at(1.22, low, s)])
    tip = [at(1.30, 2.02, 17.52), at(1.97, 2.01, 18.12), at(1.97, 1.99, 18.12), at(1.7, 1.97, 17.8), at(1.30, 1.97, 17.52)]
    boom.rings(rows + [tip], "skin", closed=True)
    boom.fan(tip[::-1], "skin")
    spine = Shape()
    rows = [[at(0.0, h, s), at(w, h - 0.03, s), at(w, l, s), at(0.0, l - 0.02, s)] for s, w, l, h in ((15.5, 0.17, 1.30, 2.20), (16.6, 0.15, 1.55, 2.05), (17.70, 0.05, 1.78, 1.86))]
    spine.rings(rows, "skin")
    spine.fan(rows[-1][::-1], "skin")
    fixed.triangles += boom.triangles + boom.mirrored().triangles + spine.triangles + spine.mirrored().triangles

    # --- Nozzles: two flaps between fixed side walls
    outline = [(0.19, 15.50), (1.20, 15.50), (1.20, 16.45), (0.695, 17.02), (0.19, 16.45)]

    def flap(outer, inner):
        shape = Shape()
        height = lambda pair, s: pair[0] + (pair[1] - pair[0]) * (s - 15.5) / 1.52
        a = [at(w, height(outer, s), s) for w, s in outline]
        b = [at(w, height(inner, s), s) for w, s in outline]
        upper = outer[0] > inner[0]
        shape.fan(a[::-1] if upper else a, "nozzle")
        shape.fan(b if upper else b[::-1], "hot")
        for i in range(len(a)):
            j = (i + 1) % len(a)
            shape.quad(*((a[i], a[j], b[j], b[i]) if upper else (a[j], a[i], b[i], b[j])), "nozzle")
        return shape

    movers["Nozzle_Upper"] = flap((2.17, 1.96), (2.05, 1.90))
    movers["Nozzle_Lower"] = flap((1.27, 1.52), (1.39, 1.58))
    for w in (0.17, 1.20):
        plate = box(at(w, 1.36, 15.5), at(w + 0.025, 2.08, 16.2), "nozzle")
        fixed.triangles += plate.triangles + plate.mirrored().triangles

    # --- Canopy
    hole = canopy_outline()
    fore.cut(hole, FROM_ABOVE, (0.0, 1.0, 0.0))
    fixed.triangles += fore.triangles
    # Behind the opening: a dark tub under the cockpit that the game builds.
    tub_top = hole
    tub = Shape()
    edge_y = lambda w, s: fore_edge_y(s) + (fore_top(s) - fore_edge_y(s)) * (1 - min(abs(w) / fore_edge_w(s), 1.0) ** 1.8)
    upper = [at(w, edge_y(w, s), s) for w, s in tub_top]
    # Wider than the hole, for the consoles and the pedals.
    longer = lambda s: 4.1 + (s - 4.1) * 1.25
    wide = [at(w * 1.2, min(edge_y(w, s) - 0.30, 2.10), longer(s)) for w, s in tub_top]
    lower = [at(w * 1.2, 1.45, longer(s)) for w, s in tub_top]
    tub.rings([upper, wide, lower], "dark", closed=True)
    fixed.triangles += tub.triangles + tub.reversed().triangles
    floor = Shape()
    floor.fan(lower[::-1], "dark")
    floor.fan(lower, "dark")
    fixed.triangles += floor.triangles
    glass_top = curve([(2.62, 2.41), (3.2, 2.80), (3.8, 3.09), (4.35, 3.21), (4.9, 3.15), (5.62, 2.90)])
    half_w = line(sorted((s, w) for w, s in hole if w >= 0))
    glass, frame = Shape(), Shape()
    rows = []
    n = count(14, 6)
    for s in spread(2.62, 5.62, count(18, 7)):
        w = max(half_w(s), 0.004)
        base = edge_y(w, s)
        top = max(glass_top(s), base + 0.002)
        row = []
        for i in range(n + 1):
            angle = math.pi * i / n
            x = -math.cos(angle)
            # Sides stand up before they lean in, as in the front view.
            row.append(at(w * math.copysign(abs(x) ** 0.92, x), base + (top - base) * math.sin(angle) ** 0.85, s))
        rows.append(row)
    glass.rings(rows, "glass")
    parts["Canopy"] = glass
    rail = [at(w * 1.02, edge_y(w, s) + 0.004, s) for w, s in hole]
    for p, q in zip(rail, rail[1:] + rail[:1]):
        if detail < 2:
            frame += rod(p, q, 0.022, "frame", 6 if detail == 0 else 4)
    fixed.triangles += frame.triangles

    # Lights on the wing tips.
    for side, paint in ((1, "green"), (-1, "red")):
        light = box(at(6.70, 1.60, 12.95), at(6.795, 1.645, 13.2), paint)
        fixed.triangles += (light if side > 0 else light.mirrored()).triangles

    # --- Landing gear
    sides = {0: 12, 1: 8, 2: 5}[detail]
    # Nose: straight up from the axle and forward into its bay.
    pivot = at(0.0, 1.50, 5.72)
    axle = at(0.0, 0.305, 5.80)
    leg = rod(pivot, mix(pivot, axle, 0.62), 0.065, "white", sides)
    leg += rod(mix(pivot, axle, 0.55), add(axle, (0, 0.10, 0)), 0.042, "metal", sides)
    for x in (-0.15, 0.15):
        leg += rod(add(axle, (x, 0.34, 0)), add(axle, (x, 0, 0)), 0.024, "white", sides)
    leg += rod(add(axle, (-0.17, 0.34, 0)), add(axle, (0.17, 0.34, 0)), 0.035, "white", sides)
    leg += rod(add(axle, (-0.17, 0, 0)), add(axle, (0.17, 0, 0)), 0.026, "metal", sides)
    if detail < 2:
        leg += rod(mix(pivot, axle, 0.45), add(pivot, (0, -0.06, -0.20)), 0.03, "white", sides)
        for x in (-0.09, 0.09):
            leg += rod(add(mix(pivot, axle, 0.42), (x, 0, -0.05)), add(mix(pivot, axle, 0.42), (x, 0, -0.12)), 0.055, "metal", sides)
    parts["Gear_Nose"] = leg
    parts["Wheel_Nose"] = af.wheel(axle, (1.0, 0.0, 0.0), 0.30, 0.22, detail)
    gear.append(("Gear_Nose", pivot, turn_about((1, 0, 0), math.radians(97.0))))
    gear.append(("Wheel_Nose", axle, (0, 0, 0, 1)))
    # Main: swings forward and turns, so that the wheel lies along the side wall.
    pivot = at(1.33, 1.62, 12.28)
    axle = at(1.615, 0.465, 11.92)
    lower_end = add(axle, (-0.23, 0.05, 0.0))
    leg = rod(pivot, mix(pivot, lower_end, 0.60), 0.085, "white", sides)
    leg += rod(mix(pivot, lower_end, 0.52), lower_end, 0.055, "metal", sides)
    leg += rod(lower_end, add(axle, (0.10, 0, 0)), 0.048, "metal", sides)
    if detail < 2:
        leg += rod(mix(pivot, lower_end, 0.50), add(pivot, (-0.02, -0.02, -0.50)), 0.035, "white", sides)
    parts["Gear_Main_R"] = leg
    parts["Wheel_Main_R"] = af.wheel(axle, (1.0, 0.0, 0.0), 0.465, 0.29, detail)
    stowed = at(1.365, 1.49, 10.985)
    # The leg points at the stowed wheel, and the axle through the side wall.
    long_way = sub(axle, pivot)
    turn = turn_to(long_way, (1.0, 0.0, 0.0), sub(stowed, pivot), out)
    gear.append(("Gear_Main_R", pivot, turn))
    where = turned(axle, turn, pivot)
    direction = turned((1.0, 0.0, 0.0), turn)
    if report:
        print("# main wheel stowed at", [round(v, 3) for v in where], "axle", [round(v, 3) for v in direction], file=sys.stderr)
    # What is left of the axle's direction is taken by the wheel.
    q = turn_to(direction, sub(stowed, pivot), out, sub(stowed, pivot)) if abs(af.dot(direction, out)) < 0.9999 else (0, 0, 0, 1)
    back = (-turn[0], -turn[1], -turn[2], turn[3])
    axis = turned(q[:3], back)
    gear.append(("Wheel_Main_R", axle, (*axis, q[3])))

    # --- The left side
    model.part("Airframe", fixed)
    flip_turn = lambda q: (q[0], -q[1], -q[2], q[3])
    flip = lambda p: (-p[0], p[1], p[2])
    for name, shape in movers.items():
        model.part(name + "_L", shape.mirrored())
        model.part(name + "_R", shape)
    for name in list(parts):
        if name.endswith("_R") and name[:-2] + "_L" not in parts:
            parts[name[:-2] + "_L"] = parts[name].mirrored()
            for group in (gear, bays):
                group += [(name[:-2] + "_L", flip(p), flip_turn(q)) for n, p, q in group if n == name]
    for name, shape in parts.items():
        parent = name.replace("Wheel", "Gear") if name.startswith("Wheel") else None
        model.part(name, shape, parent)

    if report:
        describe(gear, bays)
    return model


def describe(gear, bays):
    number = lambda values, digits: " ".join(f"{v:.{digits}f}" for v in (round(v, digits) + 0.0 for v in values))
    hinges = {
        "Leading_Flap": (at(2.5, wing_y(2.5), 9.24), at(6.78, wing_y(6.78), 13.10), (0, 0, 0, 0, 1)),
        "Flaperon": (at(2.98, wing_y(2.98), 14.32), at(4.5, wing_y(4.5), 14.064), (0, 20, 0, 1, 0)),
        "Aileron": (at(4.5, wing_y(4.5), 14.064), at(5.95, wing_y(5.95), 13.82), (0, 25, 0, 0.5, 0)),
        "Stabilator": (at(1.9, 2.0, 17.2), at(4.4, 2.0, 17.2), (-25, 8, 0, 0, 0)),
        "Nozzle_Upper": (at(0.19, 2.11, 15.52), at(1.2, 2.11, 15.52), (-20, 0, 0, 0, 0)),
        "Nozzle_Lower": (at(0.19, 1.33, 15.52), at(1.2, 1.33, 15.52), (-20, 0, 0, 0, 0)),
    }
    fin_up = unit((FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1], 0.0))
    low = add(at(*FIN_ROOT, line(RUDDER_LINE)(0.16)), fin_up, 0.16)
    high = add(at(*FIN_ROOT, line(RUDDER_LINE)(3.22)), fin_up, 3.22)
    hinges["Rudder"] = (low, high, (0, 0, 30, 0, 0))
    print("model.surfaces = " + " ".join(f"{name}_{side}" for name in hinges for side in "LR") + "\n")
    for name, (a, b, (elevator, aileron, rudder, trailing, leading)) in hinges.items():
        for side in "LR":
            # From left to right on both sides, so that a positive angle lowers a rear edge; upwards for a rudder.
            if side == "L":
                first, second = ((-b[0], *b[1:]), (-a[0], *a[1:])) if name != "Rudder" else ((-a[0], *a[1:]), (-b[0], *b[1:]))
                sign = 1
            else:
                first, second, sign = a, b, -1
            # Right-handed about +x a rear edge (+z) goes down.
            values = {"elevator_deg": elevator, "aileron_deg": sign * aileron, "rudder_deg": rudder}
            values.update({"trailing_flap": trailing, "leading_flap": -leading})
            print(f"surface.{name}_{side}.hinge_a_m = {number(first, 4)}")
            print(f"surface.{name}_{side}.hinge_b_m = {number(second, 4)}")
            for key, value in values.items():
                print(f"surface.{name}_{side}.{key} = {value + 0:g}")
            print()
    for title, group in (("gear", gear), ("bay", bays)):
        # Legs before their wheels.
        group.sort(key=lambda part: ["Gear", "Whee", "Door", "Bay_"].index(part[0][:4]))
        print(f"model.{title}_parts = " + " ".join(name for name, _, _ in group) + "\n")
        for name, pivot, q in group:
            size = math.sqrt(sum(v * v for v in q))
            print(f"{title}.{name}.pivot_m = {number(pivot, 4)}")
            door = name.startswith("Door")
            turn = "open" if title == "bay" else "stowed"
            print(f"{title}.{name}.{turn}_xyzw = {number([v / size for v in q], 6)}")
            if title == "gear":
                print(f"gear.{name}.moves_from = {0 if door else 0.25}")
                print(f"gear.{name}.moves_to = {0.3 if door else 1}")
            print()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    for level in (0, 1, 2):
        made = build(level, level == 0)
        made.write(f"{sys.argv[1]}/f22a_lod{level}.glb")
        print(f"level {level}: {made.triangles()} triangles", file=sys.stderr)
