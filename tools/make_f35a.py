#!/usr/bin/env python3
"""Builds the 3D model of the F-35A in three levels of detail, and prints its moving parts for aircraft.cfg.

usage: python3 tools/make_f35a.py FOLDER

Outlines were measured on a public drawing and fitted to the published length, span and height; docs/reference/F35A.md has
the sources and says what is estimated. Needs nothing beyond Python 3 and takes about a second.
"""

import math
import sys

import airframe as af
from airframe import Shape, Sheet, Turned, Wing, add, box, curve, line, mix, rod, spread, sub, turn_about, turn_to, turned, unit

ORIGIN_S = 9.4  # Metres behind the nose tip: a little ahead of the main wheels.
LENGTH, HALF_SPAN, HEIGHT = 15.67, 5.35, 4.38


def at(w, y, s):
    return (w, y, s - ORIGIN_S)


# --- Outlines: s, then half width w or height y -----------------------------------------------------------------------

fore_top = curve([(0, 1.77), (0.2, 1.87), (1.18, 2.11), (1.80, 2.31), (2.55, 2.62), (3.1, 2.86), (3.7, 2.92), (4.27, 2.90), (4.8, 3.02), (6.2, 2.96)])
fore_edge_w = curve([(0, 0.0), (0.3, 0.19), (0.62, 0.32), (1.1, 0.46), (1.92, 0.62), (3.15, 0.75), (3.84, 0.85), (4.5, 0.95), (5.2, 0.96), (6.2, 0.85)])
fore_edge_y = curve([(0, 1.77), (1.18, 1.81), (3.0, 1.93), (4.5, 2.0), (6.2, 2.0)])
fore_low = curve([(0, 1.77), (0.2, 1.66), (1.18, 1.30), (1.8, 1.20), (2.55, 1.14), (4.3, 1.10), (6.2, 0.98)])

main_top = curve([(4.2, 2.6), (4.8, 2.98), (6.2, 2.95), (8.0, 2.83), (12.0, 2.73), (13.3, 2.62)])
main_edge_w = curve([(4.2, 1.47), (4.65, 1.60), (5.5, 1.66), (7.1, 1.70), (8.0, 1.78), (12.0, 1.80), (13.3, 1.62)])
main_edge_y = curve([(4.2, 2.0), (8.0, 2.0), (13.3, 2.0)])
main_low_w = curve([(4.2, 1.18), (5.2, 1.26), (6.5, 1.30), (10.5, 1.30), (12.0, 1.15), (13.3, 0.72)])
main_low_y = curve([(4.2, 1.22), (5.2, 1.09), (6.4, 0.96), (10.2, 0.93), (11.4, 0.86), (12.1, 0.92), (13.3, 1.27)])
main_inner_top = line([(4.2, 1.0), (4.66, 0.97), (5.2, 0.80), (5.8, 0.0)])
main_inner_low = line([(4.2, 0.74), (5.1, 0.66), (6.1, 0.0)])
# Height between edge (0) and top (1) at a part of the half width, from the front view.
crown = curve([(0.0, 1.0), (0.12, 0.98), (0.27, 0.86), (0.50, 0.50), (0.75, 0.21), (1.0, 0.0)])

WING_LE = [(1.2, 6.90), (1.70, 7.18), (2.35, 8.02), (5.35, 9.99)]
WING_TE = [(1.2, 12.60), (5.35, 11.55)]
WING_FLAP_LINE = [(1.2, 11.87), (4.75, 10.97)]
WING_SLAT_LINE = [(2.35, 8.38), (5.35, 10.34)]
STAB_LE = [(1.05, 12.42), (3.43, 13.97)]
STAB_TE = [(1.05, 15.67), (3.43, 15.05)]
FIN_ROOT, FIN_TIP = (1.42, 2.15), (2.28, 4.38)  # w, y.
FIN_H = math.hypot(FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1])
FIN_LE = [(0.0, 11.35), (FIN_H, 13.53)]
FIN_TE = [(0.0, 13.95), (FIN_H, 14.90)]
RUDDER_LINE = [(0.0, 13.27), (FIN_H, 14.47)]
RUDDER_FROM = 0.18

# Doors: (w, s) from below, (s, y) from the side. Counter-clockwise there.
NOSE_DOOR = [(0.0, 2.62), (0.24, 2.76), (0.24, 4.26), (0.0, 4.40)]
MAIN_BAY = [[(w0, 6.50), (w1, 6.50), (w1, 10.62), (w0, 10.62)] for w0, w1 in ((0.16, 0.50), (0.50, 1.07))]
MAIN_DOOR = [(8.90, 1.12), (10.95, 1.12), (11.15, 1.42), (10.98, 1.80), (9.08, 1.80), (8.90, 1.46)]

wing_y = line([(1.2, 2.03), (5.35, 2.02)])


def nose_section(s, count):
    """Right half, from the top over the edge to the bottom."""
    top, w, y, low = fore_top(s), fore_edge_w(s), fore_edge_y(s), fore_low(s)
    points = []
    for i in range(count + 1):
        t = math.sin(math.pi / 2 * i / count)
        points.append(at(w * t, y + (top - y) * (1 - t**2.3), s))
    for i in range(1, count + 1):
        t = math.cos(math.pi / 2 * i / count)
        # The bump ahead of the inlet, which turns away the slow air near the skin. It grows out of the side.
        bump = 0.24 * max(0.0, 1 - ((s - 4.85) / 1.25) ** 2) ** 1.5 * math.sin(math.pi * min(i / count / 0.9, 1.0))
        points.append(at(w * t + bump, y + (low - y) * (1 - t**2.0), s))
    return points


def lip(w, y):
    """Where the skin around the air inlet begins: a plane that leans back, with its upper outer corner in front."""
    return 7.156 - 0.872 * w - 0.833 * y


def main_section(part, end, count):
    """Right half behind the inlet lip (part 0) as far as `end` (part 1), from inside top to inside bottom."""

    def s_of(w, y):
        front = lip(w, y)
        return front + (end - front) * part

    points = []
    rough = 4.7 + (end - 4.7) * part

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
    "grey": (104, 110, 114),
    "edge": (126, 132, 136),
    "nose": (97, 103, 107),
    "tape": (112, 118, 122),
    "seam": (76, 81, 85),
    "line": (90, 95, 99),
    "mark": (62, 67, 71),
    "worn": (99, 105, 109),
    "black": (24, 25, 27),
}


def plan(sheet, under):
    sides = (1,) if under else (1, -1)
    sheet.fill([(-6.0, -0.2), (6.0, -0.2), (6.0, 16.2), (-6.0, 16.2)], "grey")
    both = lambda points: [[(side * w, s) for w, s in points] for side in sides]
    for one in both([(0.0, -0.1), (0.8, -0.1), (0.8, 1.32), (0.3, 1.24), (0.0, 1.32)]):
        sheet.fill(one, "nose")
    for edge in (WING_LE[1:], [(1.9, 12.42), (5.35, 11.55)], STAB_LE, STAB_TE):
        for one in both(edge):
            sheet.stroke(one, 0.36, "edge")
    for one in both([(5.35, 9.9), (5.35, 11.6)]):
        sheet.stroke(one, 0.26, "edge")
    thin, wide = 0.012, 0.022
    for one in both([(0.0, 1.32), (0.3, 1.24), (0.55, 1.36)]):
        sheet.stroke(one, wide, "seam")
    # Joints of the skin are covered with paler tape, zigzag across the wind.
    if under:
        for s in (4.9, 6.15, 11.0, 12.1):
            sheet.saw((0.0, s), (1.2, s), 0.2, 0.05, "tape")
        for outline in (NOSE_DOOR, MAIN_BAY[0], MAIN_BAY[1]):
            sheet.stroke(outline, wide, "seam", closed=True)
        for s in (6.50, 10.62):
            sheet.saw((0.16, s), (1.07, s), 0.2, 0.06, "tape")
    else:
        for s in (5.4, 6.4, 8.3, 10.2, 11.7):
            for side in sides:
                sheet.saw((side * 0.05, s), (side * 1.5, s), 0.2, 0.05, "tape")
        for one in both([(0.42, 5.2), (0.62, 6.6), (0.66, 12.9)]):
            sheet.stroke(one, 0.05, "tape")
        # In-flight refuelling door and its guide marks.
        sheet.stroke([(0.0, 7.25), (0.22, 7.45), (0.22, 8.0), (0.0, 8.2), (-0.22, 8.0), (-0.22, 7.45)], wide, "seam", True)
        for one in both([(0.30, 6.55), (0.18, 7.2)]):
            sheet.stroke(one, 0.05, "mark")
        for s in (6.7, 6.95):
            sheet.stroke([(-0.16, s), (0.16, s)], 0.04, "mark")
        for side in sides:
            for i in range(5):
                s = 6.05 + 0.15 * i
                sheet.saw((side * 1.40, s), (side * 1.62, s), 0.07, 0.035, "black")
        diamond = lambda w, s, r: [(w, s - r), (w + r, s), (w, s + r), (w - r, s)]
        sheet.stroke(diamond(-0.85, 7.7, 0.1), thin, "seam", closed=True)
        sheet.fill(diamond(0.0, 1.55, 0.06), "mark")
    leading, trailing = line(WING_LE), line(WING_TE)
    for part in (0.35, 0.65):
        for one in both([(w, leading(w) + (trailing(w) - leading(w)) * part) for w in (2.4, 5.0)]):
            sheet.stroke(one, 0.04, "tape")
    for one in both(WING_SLAT_LINE) + both([(1.86, line(WING_FLAP_LINE)(1.86)), (4.75, 10.97)]):
        sheet.stroke(one, wide, "seam")
    for w in (1.86, 4.75):
        for one in both([(w, line(WING_FLAP_LINE)(w)), (w, trailing(w))]):
            sheet.stroke(one, wide, "seam")
    for one in both([(2.35, leading(2.35)), (2.35, 8.38)]):
        sheet.stroke(one, wide, "seam")
    # Dust and wear: short streaks in the wind, the same ones each time.
    seed = 7
    for _ in range(300):
        seed = (seed * 1103515245 + 12345) % 2**31
        w = (seed % 10007) / 10007 * 10.4 - 5.2
        seed = (seed * 1103515245 + 12345) % 2**31
        s = 4.0 + (seed % 10007) / 10007 * 11.0
        if (seed >> 8) % 3 == 0:
            sheet.stroke([(w, s), (w, s + 0.15 + (seed >> 12) % 40 / 100)], 0.008, "worn")
    if not under:
        sheet.star((-4.45, 10.38), 0.22, "mark", "grey")
        sheet.text((3.75, 10.35), 0.30, "USAF", "mark")


def profile(sheet, left):
    """The side view. On the right side the nose points to the right, so that letters read forwards."""
    along = (lambda s: s) if left else (lambda s: -s)
    place = lambda s, y: (along(s), -y)
    sheet.fill([place(s, y) for s, y in ((-0.5, 0), (16.4, 0), (16.4, 4.6), (-0.5, 4.6))], "grey")
    sheet.fill([place(*p) for p in ((-0.1, 1.2), (1.24, 1.1), (1.36, 1.5), (1.22, 1.8), (1.32, 2.3), (-0.1, 2.3))], "nose")
    sheet.stroke([place(1.24, 1.1), place(1.36, 1.5), place(1.22, 1.8), place(1.32, 2.3)], 0.022, "seam")
    fin = lambda h, s: (s, FIN_ROOT[1] + (FIN_TIP[1] - FIN_ROOT[1]) * h / FIN_H)
    for edge in (FIN_LE, FIN_TE):
        sheet.stroke([place(*fin(h, s)) for h, s in edge], 0.32, "edge")
    sheet.stroke([place(13.4, 4.38), place(15.0, 4.38)], 0.2, "edge")
    sheet.stroke([place(*fin(0.75, 12.6)), place(*fin(1.55, 13.25))], 0.07, "edge")  # Formation light.
    # The lens-shaped cover of a side sensor, and a hatch.
    sheet.fill([place(*p) for p in ((2.10, 1.60), (2.22, 1.54), (2.34, 1.60), (2.22, 1.72))], "black")
    hatch = [(3.35, 1.95), (3.55, 1.95), (3.70, 1.75), (3.60, 1.60), (3.70, 1.42), (3.55, 1.25), (3.35, 1.25), (3.22, 1.42), (3.32, 1.60), (3.22, 1.75)]
    sheet.stroke([place(*p) for p in hatch], 0.05, "tape", closed=True)
    for s in (5.6, 7.2, 8.4, 11.6, 12.4):
        sheet.stroke([place(s, 1.95), place(s + 0.12, 1.55), place(s, 1.2), place(s + 0.1, 0.9)], 0.05, "tape")
    sheet.stroke([place(4.6, 1.62), place(12.8, 1.62)], 0.012, "line")
    sheet.fill([place(*p) for p in ((4.85, 1.80), (5.55, 1.80), (5.55, 1.86), (4.85, 1.86))], "edge")
    sheet.stroke([place(*p) for p in MAIN_DOOR], 0.022, "seam", closed=True)
    sheet.stroke([place(*fin(h, s)) for h, s in RUDDER_LINE], 0.022, "seam")
    sheet.star(place(2.95, 1.62), 0.14, "mark", "grey")
    right = (1.0, 0.0)
    start = 12.95 if left else 13.85
    sheet.text(place(start, 3.42), 0.40, "HL", "mark", right)
    sheet.text(place(start - (0.10 if left else -0.10), 2.92), 0.16, "AF 13", "mark", right)


def sheets(detail):
    scale = 124.0
    top = Sheet((2048, 1536), scale, (-0.15, -1536 / scale / 2), COLORS)
    plan(Turned(top), False)
    under = Sheet((2048, 768), scale, (-0.15, -0.1), COLORS)
    plan(Turned(under), True)
    left = Sheet((2048, 560), scale, (-0.15, -4.45), COLORS)
    profile(left, True)
    right = Sheet((2048, 560), scale, (-16.36, -4.45), COLORS)
    profile(right, False)
    return af.wrapped({"top": top, "under": under, "left": left, "right": right}, detail, ORIGIN_S)


def egg(middle, radii, around, paint):
    """An ellipsoid, for fairings that are half sunk into the skin."""
    shape = Shape()
    ring = lambda a: [
        (
            middle[0] - radii[0] * math.sin(a) * math.cos(2 * math.pi * i / around),
            middle[1] + radii[1] * math.sin(a) * math.sin(2 * math.pi * i / around),
            middle[2] - radii[2] * math.cos(a),
        )
        for i in range(around)
    ]
    shape.rings([ring(a) for a in spread(0.02, math.pi - 0.02, around)], paint, closed=True)
    return shape


FROM_ABOVE = lambda p: (p[0], p[2] + ORIGIN_S)
FROM_SIDE = lambda p: (p[2] + ORIGIN_S, p[1])


HOOK_BAY = [(0.0, 11.50), (0.12, 11.50), (0.12, 13.20), (0.0, 13.20)]  # w, s.


def canopy_outline(detail=0):
    # Pointed in front and behind, straight sides.
    half = [(0.0, 1.80), (0.24, 2.05), (0.42, 2.50), (0.52, 3.05), (0.53, 3.60), (0.47, 4.15), (0.31, 4.55), (0.0, 4.76)]
    half = af.smooth_outline(half, detail, pointed=True)
    return half + [(-w, s) for w, s in half[-2:0:-1]]


def build(detail, report):
    fine = {0: 1.0, 1: 0.55, 2: 0.32}[detail]
    count = lambda n, least=1: max(round(n * fine), least)
    # Gold in the coating of the glass, which keeps radar out.
    made = af.Assembly(af.materials(glass=(0.13, 0.115, 0.08)), sheets(detail))
    fixed = Shape()

    # --- Fuselage
    stations = [0.0, 0.05, 0.13, 0.28, 0.5, 0.85, 1.3] + spread(1.8, 3.6, count(6, 3)) + spread(3.6, 6.1, count(14, 5))[1:] + [6.2]
    fore = Shape()
    fore.rings([nose_section(s, count(9, 4)) for s in stations], "skin")
    fore += fore.mirrored()

    end = 6.2
    rows = [main_section(i / count(7, 3), end, count(10, 4)) for i in range(count(7, 3) + 1)]
    body = Shape()
    body.rings(rows, "skin", closed=False)
    inner = [[row[-1], row[0]] for row in rows]
    body.rings(inner, "skin")
    aft = spread(end, 13.3, count(14, 5))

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
    # The plate that the engine comes out of.
    plate = aft_section(13.3)
    def on_nozzle(p):
        angle = math.atan2(p[1] - 1.945, p[0])
        return at(0.60 * math.cos(angle) if p[0] > 0.0 else 0.0, 1.945 + 0.60 * math.sin(angle), 13.3)
    for p, q in zip(plate, plate[1:]):
        body.quad(p, on_nozzle(p), on_nozzle(q), q, "frame")

    # Air duct: from the lip inwards and up to the engine.
    ring = rows[0]
    middle = (1.20, 1.58)

    def duct(part):
        # As far as the front of the weapon bays.
        size = 0.955 - 0.25 * part
        return [
            (middle[0] + (x - middle[0]) * size, middle[1] + (y - middle[1]) * size, z + 0.02 + (6.46 - ORIGIN_S - z) * part)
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
    down, out = (0.0, -1.0, 0.0), unit((1.06, -0.48, 0.0))
    # Nose gear: two halves, hinged outside.
    half, start, stop = NOSE_DOOR[1][0], NOSE_DOOR[0][1], NOSE_DOOR[3][1]
    for side, name in ((1, "Door_Nose_R"), (-1, "Door_Nose_L")):
        outline = NOSE_DOOR if side > 0 else [(-w, s) for w, s in NOSE_DOOR[::-1]]
        leaf = (name, at(side * half, 1.13, start), at(side * half, 1.13, stop), side * 95.0)
        made.opening(fore, [outline], FROM_ABOVE, down, (0.0, 0.60, 0.0), [leaf], "gear")

    # Everything on the right is mirrored to the left: cut there, then copy.
    def on_side(y, s):
        low, high = main_low_y(s), main_edge_y(s)
        return at(main_low_w(s) + (main_edge_w(s) - main_low_w(s)) * (y - low) / (high - low), y, s)

    inwards = lambda depth: tuple(-depth * v for v in out)
    leaf = ("Door_Main_R", on_side(1.80, 9.08), on_side(1.80, 10.98), 80.0)
    made.opening(body, [MAIN_DOOR], FROM_SIDE, out, inwards(0.42), [leaf], "gear")
    # Weapon bay: two leaves, hinged at the keel and outside.
    under = main_low_y(8.5) - 0.02
    leaves = [
        ("Bay_Main_Inner_R", at(0.16, under - 0.02, 6.50), at(0.16, under - 0.02, 10.62), -92.0),
        ("Bay_Main_Outer_R", at(1.07, under, 6.50), at(1.07, under, 10.62), 100.0),
    ]
    made.opening(body, MAIN_BAY, FROM_ABOVE, down, (0.0, 0.70, 0.0), leaves, "bay")
    # Arresting hook, behind two doors of its own.
    keel = lambda s, above: at(0.0, main_low_y(s) - 0.036 + above, s)
    hinge = [at(HOOK_BAY[1][0], main_low_y(HOOK_BAY[i][1]) - 0.035, HOOK_BAY[i][1]) for i in (1, 2)]
    made.opening(body, [HOOK_BAY], FROM_ABOVE, down, (0.0, 0.26, 0.0), [("Door_Hook_R", *hinge, 100.0)], "hook")
    made.others["Hook"] = af.arresting_hook(keel(11.62, 0.16), keel(13.12, 0.16), {0: 12, 1: 8, 2: 5}[detail])

    fixed.triangles += body.triangles + body.mirrored().triangles

    # --- Wings and tails
    wing = Wing(WING_LE, WING_TE, line([(1.2, 0.040), (5.35, 0.038)]), lambda h, s, up: at(h, wing_y(h) + up, s), detail)
    flat = wing.panel(1.2, 2.35, None, WING_FLAP_LINE)
    flat += wing.panel(2.35, 4.75, WING_SLAT_LINE, WING_FLAP_LINE)
    flat += wing.panel(4.75, 5.35, WING_SLAT_LINE, None)
    flat += wing.panel(1.2, 1.86, WING_FLAP_LINE, None)
    fixed.triangles += flat.triangles + flat.mirrored().triangles
    gap = 0.001
    ahead = lambda points, by: [(h, s + by) for h, s in points]
    movers = {
        "Leading_Flap": wing.panel(2.35 + gap, 5.35, None, ahead(WING_SLAT_LINE, -gap)),
        "Flaperon": wing.panel(1.86 + gap, 4.75 - gap, ahead(WING_FLAP_LINE, gap), None),
    }
    stab = Wing(STAB_LE, STAB_TE, 0.036, lambda h, s, up: at(h, 1.96 + up, s), detail)
    # Its inner part lies behind the boom that carries it.
    movers["Stabilator"] = stab.panel(1.05, 1.62, [(1.05, 14.30), (1.62, 14.16)], None)
    movers["Stabilator"] += stab.panel(1.62 + gap, 3.43)
    fin_up = unit((FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1], 0.0))
    fin_out = (fin_up[1], -fin_up[0], 0.0)

    def on_fin(h, s, up):
        return add(add(at(FIN_ROOT[0], FIN_ROOT[1], s), fin_up, h), fin_out, up)

    fin = Wing([(-0.35, 11.03)] + FIN_LE, [(-0.35, 13.81)] + FIN_TE, 0.04, on_fin, detail)
    upright = fin.panel(-0.35, RUDDER_FROM)
    upright += fin.panel(RUDDER_FROM, FIN_H, None, RUDDER_LINE)
    fixed.triangles += upright.triangles + upright.mirrored().triangles
    movers["Rudder"] = fin.panel(RUDDER_FROM + gap, FIN_H, ahead(RUDDER_LINE, gap), None)

    # --- Booms beside the engine, the nozzle with its saw teeth
    boom = Shape()
    rows = []
    for s, w0, w1, low, high in ((12.9, 0.62, 1.70, 1.40, 2.36), (13.5, 0.70, 1.62, 1.62, 2.24), (14.05, 0.78, 1.60, 1.84, 2.08), (14.22, 0.95, 1.58, 1.93, 1.99)):
        rows.append([at(w0, high, s), at(w1, (high + 2.0) / 2, s), at(w1, (low + 1.95) / 2, s), at(w0 + 0.1, low, s), at(w0, (low + high) / 2, s)])
    boom.rings(rows, "skin", closed=True)
    boom.fan(rows[-1][::-1], "skin")
    fixed.triangles += boom.triangles + boom.mirrored().triangles
    teeth = {0: 15, 1: 15, 2: 8}[detail]
    n = 2 * teeth

    def circle(s, r, y, tooth=0.0):
        turn = lambda i: 2 * math.pi * i / n
        return [at(-r * math.cos(turn(i)), y + r * math.sin(turn(i)), s + (tooth if i % 2 else -tooth)) for i in range(n)]

    nozzle = Shape()
    nozzle.rings([circle(12.9, 0.62, 1.94), circle(13.32, 0.655, 1.945, 0.05)], "metal", closed=True)
    rows = [circle(13.30, 0.645, 1.945, 0.05), circle(13.62, 0.58, 1.965), circle(14.02, 0.40, 1.99, 0.045)]
    nozzle.rings(rows, "nozzle", closed=True)
    nozzle.rings([rows[-1], circle(14.0, 0.385, 1.99, 0.045), circle(13.6, 0.50, 1.965), circle(12.9, 0.56, 1.945), circle(12.0, 0.50, 1.93)], "hot", closed=True)
    nozzle.fan(circle(12.0, 0.50, 1.93)[::-1], "dark")
    # The flame holder behind the turbine: two rings and a cone.
    nozzle += af.flame_holder(at(0.0, 1.93, 12.25), 0.46, n)
    fixed.triangles += nozzle.triangles

    # The window of the targeting sensor under the nose, and the fairing over the gun on the left.
    sensor = Shape()
    ring = lambda s, w, y: [at(-w, 1.30, s), at(-w * 0.7, y, s), at(w * 0.7, y, s), at(w, 1.30, s)]
    rows = [ring(1.28, 0.05, 1.27), ring(1.50, 0.19, 1.14), ring(1.78, 0.20, 1.12), ring(2.05, 0.07, 1.17)]
    sensor.rings(rows, "dark")
    sensor += sensor.reversed()
    fixed.triangles += sensor.triangles
    fixed.triangles += egg(at(-1.08, 2.25, 6.35), (0.15, 0.085, 1.05), count(10, 5), "skin").triangles

    # --- Canopy
    hole = canopy_outline(detail)
    fore.cut(hole, FROM_ABOVE, (0.0, 1.0, 0.0))
    fixed.triangles += fore.triangles
    # Behind the opening: a dark tub under the cockpit that the game builds.
    tub_top = hole
    tub = Shape()
    edge_y = lambda w, s: fore_edge_y(s) + (fore_top(s) - fore_edge_y(s)) * (1 - min(abs(w) / fore_edge_w(s), 1.0) ** 2.3)
    upper = [at(w, edge_y(w, s), s) for w, s in tub_top]
    # Wider than the hole, for the consoles and the pedals.
    longer = lambda s: 3.3 + (s - 3.3) * 1.15
    wide = [at(w * 1.2, min(edge_y(w, s) - 0.25, 2.15), longer(s)) for w, s in tub_top]
    lower = [at(w * 1.2, 1.74, longer(s)) for w, s in tub_top]
    tub.rings([upper, wide, lower], "dark", closed=True)
    fixed.triangles += tub.triangles + tub.reversed().triangles
    floor = Shape()
    floor.fan(lower[::-1], "dark")
    floor.fan(lower, "dark")
    fixed.triangles += floor.triangles
    glass_top = curve([(1.80, 2.32), (2.2, 2.62), (2.55, 2.87), (3.03, 3.09), (3.4, 3.14), (3.92, 3.12), (4.76, 3.01)])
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
    # A bow inside the glass, which is one piece.
    arch = lambda a: at(-0.485 * math.copysign(abs(math.cos(a)) ** 0.92, math.cos(a)), 2.40 + 0.55 * math.sin(a) ** 0.85, 2.82)
    if detail < 2:
        bow = [arch(a) for a in spread(0.0, math.pi, count(20, 6))]
        frame += af.tube(bow, 0.020, "frame", 6 if detail == 0 else 4, across=(0.0, 0.0, 1.0))
    glass += frame  # In one piece, which opens with its frame.
    made.parts["Canopy"] = glass

    # Lights on the wing tips.
    for side, paint in ((1, "green"), (-1, "red")):
        light = box(at(5.28, 2.00, 10.45), at(5.365, 2.04, 10.7), paint)
        fixed.triangles += (light if side > 0 else light.mirrored()).triangles

    # --- Landing gear
    sides = {0: 12, 1: 8, 2: 5}[detail]
    # Nose: straight up from the axle and forward into its bay.
    pivot = at(0.0, 1.50, 4.18)
    axle = at(0.0, 0.285, 4.25)
    leg = rod(pivot, mix(pivot, axle, 0.62), 0.065, "white", sides)
    leg += rod(mix(pivot, axle, 0.55), add(axle, (0, 0.10, 0)), 0.042, "metal", sides)
    turning = af.wheel(axle, (1.0, 0.0, 0.0), 0.285, 0.22, detail)  # The fork turns with the wheel.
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
    pivot = at(1.42, 1.62, 10.72)
    axle = at(2.17, 0.44, 10.27)
    lower_end = add(axle, (-0.23, 0.05, 0.0))
    leg = rod(pivot, mix(pivot, lower_end, 0.60), 0.085, "white", sides)
    leg += rod(mix(pivot, lower_end, 0.52), lower_end, 0.055, "metal", sides)
    leg += rod(lower_end, add(axle, (0.10, 0, 0)), 0.048, "metal", sides)
    if detail < 2:
        leg += rod(mix(pivot, lower_end, 0.50), add(pivot, (-0.02, -0.02, -0.50)), 0.035, "white", sides)
    made.parts["Gear_Main_R"] = leg
    made.parts["Wheel_Main_R"] = af.wheel(axle, (1.0, 0.0, 0.0), 0.44, 0.27, detail)
    stowed = at(1.36, 1.50, 9.45)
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
    flap = line(WING_FLAP_LINE)
    hinges = {
        "Leading_Flap": (at(2.35, wing_y(2.35), 8.38), at(5.35, wing_y(5.35), 10.34), (0, 0, 0, 0, 1)),
        "Flaperon": (at(1.86, wing_y(1.86), flap(1.86)), at(4.75, wing_y(4.75), flap(4.75)), (0, 22, 0, 1, 0, 10)),
        "Stabilator": (at(1.6, 1.96, 14.20), at(3.43, 1.96, 14.20), (-25, 8, 0, 0, 0)),
    }
    fin_up = unit((FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1], 0.0))
    low = add(at(*FIN_ROOT, line(RUDDER_LINE)(RUDDER_FROM)), fin_up, RUDDER_FROM)
    high = add(at(*FIN_ROOT, line(RUDDER_LINE)(FIN_H)), fin_up, FIN_H)
    hinges["Rudder"] = (low, high, (0, 0, 30, 0, 0, 25))
    return hinges


if __name__ == "__main__":
    af.main(sys.argv, __doc__, "f35a", build)
