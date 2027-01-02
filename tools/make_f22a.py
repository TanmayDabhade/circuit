#!/usr/bin/env python3
"""Builds the 3D model of the F-22A in three levels of detail, and prints its moving parts for aircraft.cfg.

usage: python3 tools/make_f22a.py FOLDER

Outlines were measured on two public drawings and fitted to the published length, span and height; docs/reference/F22A.md has
the sources and says what is estimated. Needs nothing beyond Python 3 and takes about a second.
"""

import math
import sys

import airframe as af
from airframe import Shape, Sheet, Turned, Wing, add, box, curve, line, mix, rod, spread, sub, turn_about, turn_to, turned, unit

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
    plan(Turned(top), False)
    under = Sheet((2048, 768), scale, (-0.15, -0.1), COLORS)
    plan(Turned(under), True)
    left = Sheet((2048, 560), scale, (-0.15, -5.25), COLORS)
    profile(left, True)
    right = Sheet((2048, 560), scale, (-19.15, -5.25), COLORS)
    profile(right, False)
    return af.wrapped({"top": top, "under": under, "left": left, "right": right}, detail, ORIGIN_S)


FROM_ABOVE = lambda p: (p[0], p[2] + ORIGIN_S)
FROM_SIDE = lambda p: (p[2] + ORIGIN_S, p[1])


HOOK_BAY = [(0.0, 13.25), (0.13, 13.25), (0.13, 15.45), (0.0, 15.45)]  # w, s.


def canopy_outline(detail=0):
    # Pointed in front and behind, straight sides.
    half = [(0.0, 2.62), (0.30, 3.05), (0.45, 3.55), (0.49, 4.2), (0.47, 4.85), (0.36, 5.3), (0.0, 5.62)]
    half = af.smooth_outline(half, detail)
    return half + [(-w, s) for w, s in half[-2:0:-1]]


def build(detail, report):
    fine = {0: 1.0, 1: 0.55, 2: 0.32}[detail]
    count = lambda n, least=1: max(round(n * fine), least)
    # Gold in the coating of the glass, which keeps radar out.
    made = af.Assembly(af.materials(glass=(0.11, 0.105, 0.085)), sheets(detail))
    fixed = Shape()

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
    down, out = (0.0, -1.0, 0.0), unit((0.815, -0.58, 0.0))
    # Nose gear: two halves, hinged outside.
    half, start, stop = NOSE_DOOR[1][0], NOSE_DOOR[0][1], NOSE_DOOR[3][1]
    for side, name in ((1, "Door_Nose_R"), (-1, "Door_Nose_L")):
        outline = NOSE_DOOR if side > 0 else [(-w, s) for w, s in NOSE_DOOR[::-1]]
        leaf = (name, at(side * half, 1.0, start), at(side * half, 1.0, stop), side * 95.0)
        made.opening(fore, [outline], FROM_ABOVE, down, (0.0, 0.66, 0.0), [leaf], "gear")

    # Everything on the right is mirrored to the left: cut there, then copy.
    def on_side(y, s):
        low, high = main_low_y(s), main_edge_y(s)
        return at(main_low_w(s) + (main_edge_w(s) - main_low_w(s)) * (y - low) / (high - low), y, s)

    inwards = lambda depth: tuple(-depth * v for v in out)
    leaf = ("Door_Main_R", on_side(1.72, 10.6), on_side(1.72, 12.5), 80.0)
    made.opening(body, [MAIN_DOOR], FROM_SIDE, out, inwards(0.52), [leaf], "gear")
    # Weapon bays: two leaves each, hinged outside.
    upper, lower = SIDE_BAY[0][2][1], SIDE_BAY[1][0][1]
    leaves = [
        ("Bay_Side_Upper_R", on_side(upper, 6.98), on_side(upper, 10.28), 100.0),
        ("Bay_Side_Lower_R", on_side(lower, 6.98), on_side(lower, 10.28), -100.0),
    ]
    made.opening(body, SIDE_BAY, FROM_SIDE, out, inwards(0.57), leaves, "bay")
    under = main_low_y(8.9) - 0.03
    leaves = [
        ("Bay_Main_Inner_R", at(0.035, under, 6.95), at(0.035, under, 10.85), -92.0),
        ("Bay_Main_Outer_R", at(1.02, under, 6.95), at(1.02, under, 10.85), 100.0),
    ]
    made.opening(body, MAIN_BAY, FROM_ABOVE, down, (0.0, 0.58, 0.0), leaves, "bay")

    # Arresting hook, behind two doors of its own.
    keel = lambda s, above: at(0.0, main_low_y(s) - 0.036 + above, s)
    hinge = [at(HOOK_BAY[1][0], main_low_y(HOOK_BAY[i][1]) - 0.035, HOOK_BAY[i][1]) for i in (1, 2)]
    made.opening(body, [HOOK_BAY], FROM_ABOVE, down, (0.0, 0.26, 0.0), [("Door_Hook_R", *hinge, 100.0)], "hook")
    made.others["Hook"] = af.arresting_hook(keel(13.4, 0.16), keel(15.35, 0.16), {0: 12, 1: 8, 2: 5}[detail])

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
    across = spread(0.19, 1.20, {0: 8, 1: 4, 2: 2}[detail])
    end_s = line([(0.19, 16.45), (0.695, 17.02), (1.20, 16.45)])

    def flap(outer, inner, deck):
        """Its front edge follows the deck, so that nothing is open between the two; behind, it is flat."""
        slab = lambda pair, s: pair[0] + (pair[1] - pair[0]) * (s - 15.5) / 1.52

        def row(w, pair, skin):
            points = []
            for part in (0.0, 0.12, 0.35, 0.7, 1.0):
                s = 15.5 + (end_s(w) - 15.5) * part
                bend = max(0.0, 1 - part / 0.35) if skin else 0.0
                points.append(at(w, slab(pair, s) + (deck(w) - pair[0]) * bend, s))
            return points

        shape = Shape()
        a = [row(w, outer, True) for w in across]
        b = [row(w, inner, False) for w in across]
        outside, inside = Shape(), Shape()
        outside.rings(a, "nozzle")
        inside.rings(b, "hot")
        upper = outer[0] > inner[0]
        shape += outside.reversed() if upper else outside
        shape += inside if upper else inside.reversed()
        for strip in ([r[-1] for r in a], [r[-1] for r in b]), (a[0], b[0]), (a[-1], b[-1]):
            edge = Shape()
            edge.rings(list(strip), "nozzle")
            shape += edge
            shape += edge.reversed()
        return shape

    deck = lambda w: main_edge_y(15.5) + (main_top(15.5) - main_edge_y(15.5)) * crown(w / main_edge_w(15.5)) - 0.004
    movers["Nozzle_Upper"] = flap((2.17, 1.96), (2.05, 1.90), deck)
    movers["Nozzle_Lower"] = flap((1.27, 1.52), (1.39, 1.58), lambda w: main_low_y(15.5) - 0.012 * (1 - w / 1.3) * 3 + 0.004)
    for w in (0.17, 1.20):
        plate = box(at(w, 1.36, 15.5), at(w + 0.025, 2.08, 16.2), "nozzle")
        fixed.triangles += plate.triangles + plate.mirrored().triangles

    # --- Canopy
    hole = canopy_outline(detail)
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
    for s in sorted({s for _, s in hole}):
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
    rail = [at(w * 1.02, edge_y(w, s) + 0.004, s) for w, s in hole]
    if detail < 2:
        frame += af.tube(rail, 0.018, "frame", 6 if detail == 0 else 4, closed=True)
    glass += frame  # In one piece, which opens with its frame.
    made.parts["Canopy"] = glass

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
    turning = af.wheel(axle, (1.0, 0.0, 0.0), 0.30, 0.22, detail)  # The fork turns with the wheel.
    for x in (-0.15, 0.15):
        turning += rod(add(axle, (x, 0.34, 0)), add(axle, (x, 0, 0)), 0.024, "white", sides)
    turning += rod(add(axle, (-0.17, 0.34, 0)), add(axle, (0.17, 0.34, 0)), 0.035, "white", sides)
    turning += rod(add(axle, (-0.17, 0, 0)), add(axle, (0.17, 0, 0)), 0.026, "metal", sides)
    if detail < 2:
        leg += rod(mix(pivot, axle, 0.45), add(pivot, (0, -0.06, -0.20)), 0.03, "white", sides)
        for x in (-0.09, 0.09):
            leg += rod(add(mix(pivot, axle, 0.42), (x, 0, -0.05)), add(mix(pivot, axle, 0.42), (x, 0, -0.12)), 0.055, "metal", sides)
    made.parts["Gear_Nose"] = leg
    made.parts["Wheel_Nose"] = turning
    made.gear.append(("Gear_Nose", pivot, turn_about((1, 0, 0), math.radians(97.0))))
    made.gear.append(("Wheel_Nose", axle, (0, 0, 0, 1)))
    # Main: swings forward and turns, so that the wheel lies along the side wall.
    pivot = at(1.33, 1.62, 12.28)
    axle = at(1.615, 0.465, 11.92)
    lower_end = add(axle, (-0.23, 0.05, 0.0))
    leg = rod(pivot, mix(pivot, lower_end, 0.60), 0.085, "white", sides)
    leg += rod(mix(pivot, lower_end, 0.52), lower_end, 0.055, "metal", sides)
    leg += rod(lower_end, add(axle, (0.10, 0, 0)), 0.048, "metal", sides)
    if detail < 2:
        leg += rod(mix(pivot, lower_end, 0.50), add(pivot, (-0.02, -0.02, -0.50)), 0.035, "white", sides)
    made.parts["Gear_Main_R"] = leg
    made.parts["Wheel_Main_R"] = af.wheel(axle, (1.0, 0.0, 0.0), 0.465, 0.29, detail)
    stowed = at(1.365, 1.49, 10.985)
    # The leg points at the stowed wheel, and the axle through the side wall.
    long_way = sub(axle, pivot)
    turn = turn_to(long_way, (1.0, 0.0, 0.0), sub(stowed, pivot), out)
    made.gear.append(("Gear_Main_R", pivot, turn))
    where = turned(axle, turn, pivot)
    direction = turned((1.0, 0.0, 0.0), turn)
    if report:
        print("# main wheel stowed at", [round(v, 3) for v in where], "axle", [round(v, 3) for v in direction], file=sys.stderr)
    # What is left of the axle's direction is taken by the wheel.
    q = turn_to(direction, sub(stowed, pivot), out, sub(stowed, pivot)) if abs(af.dot(direction, out)) < 0.9999 else (0, 0, 0, 1)
    back = (-turn[0], -turn[1], -turn[2], turn[3])
    axis = turned(q[:3], back)
    made.gear.append(("Wheel_Main_R", axle, (*axis, q[3])))

    model = made.finish(fixed, movers)
    if report:
        made.describe(hinge_lines())
    return model


def hinge_lines():
    """The ends of each hinge, and the degrees that it turns at full elevator, aileron, rudder, trailing and leading flaps."""
    hinges = {
        "Leading_Flap": (at(2.5, wing_y(2.5), 9.24), at(6.78, wing_y(6.78), 13.10), (0, 0, 0, 0, 1)),
        "Flaperon": (at(2.98, wing_y(2.98), 14.32), at(4.5, wing_y(4.5), 14.064), (0, 20, 0, 1, 0, 20)),
        "Aileron": (at(4.5, wing_y(4.5), 14.064), at(5.95, wing_y(5.95), 13.82), (0, 25, 0, 0.5, 0, -25)),
        "Stabilator": (at(1.9, 2.0, 17.2), at(4.4, 2.0, 17.2), (-25, 8, 0, 0, 0)),
        "Nozzle_Upper": (at(0.19, 2.11, 15.52), at(1.2, 2.11, 15.52), (-20, 0, 0, 0, 0)),
        "Nozzle_Lower": (at(0.19, 1.33, 15.52), at(1.2, 1.33, 15.52), (-20, 0, 0, 0, 0)),
    }
    fin_up = unit((FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1], 0.0))
    low = add(at(*FIN_ROOT, line(RUDDER_LINE)(0.16)), fin_up, 0.16)
    high = add(at(*FIN_ROOT, line(RUDDER_LINE)(3.22)), fin_up, 3.22)
    hinges["Rudder"] = (low, high, (0, 0, 30, 0, 0, 25))
    return hinges


if __name__ == "__main__":
    af.main(sys.argv, __doc__, "f22a", build)
