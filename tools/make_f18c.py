#!/usr/bin/env python3
"""Builds the 3D model of the F/A-18C in three levels of detail, and prints its moving parts for aircraft.cfg.

usage: python3 tools/make_f18c.py FOLDER

Outlines were measured on a public drawing and fitted to the published length, span and height; docs/reference/F18C.md has the
sources and says what is estimated. Needs nothing beyond Python 3 and takes about a second.
"""

import math
import sys

import airframe as af
from airframe import Shape, Sheet, Turned, Wing, add, box, curve, line, mix, rod, spread, sub, turn_about, turn_to, turned, unit

ORIGIN_S = 10.1  # Metres behind the nose tip: 0.8 m ahead of the main wheels.


def at(w, y, s):
    return (w, y, s - ORIGIN_S)


# --- Outlines: s, then half width w or height y -----------------------------------------------------------------------

# The slender body that runs from the nose over the cockpit and the spine to between the engines.
body_top = curve([(0, 1.82), (0.3, 1.97), (1.0, 2.20), (1.95, 2.45), (3.05, 2.66), (5.9, 2.72), (6.95, 3.09), (8.2, 3.06), (10.0, 2.96), (12.0, 2.72), (13.2, 2.48), (14.6, 2.30)])
body_w = curve([(0, 0.0), (0.15, 0.17), (0.5, 0.33), (1.2, 0.49), (1.95, 0.54), (3.6, 0.575), (6.0, 0.58), (8.4, 0.62), (10.5, 0.55), (13.0, 0.30), (14.6, 0.10)])
body_edge = curve([(0, 1.82), (1.95, 1.98), (3.6, 2.22), (6.2, 2.24), (9.0, 2.10), (14.6, 2.08)])
body_low = curve([(0, 1.82), (0.3, 1.68), (1.0, 1.51), (1.6, 1.45), (5.0, 1.42), (9.0, 1.33), (12.0, 1.34), (14.6, 1.6)])
# How square the upper half is: full beside the pilot, behind the cockpit a narrow hump on wide shoulders.
crown = line([(0.0, 2.0), (1.95, 2.0), (3.4, 3.2), (5.6, 3.2), (7.0, 1.25), (12.0, 1.1), (14.6, 1.6)])

# One engine with its air duct: inner and outer side, top and bottom, and how square its section is.
pod_in = curve([(8.9, 0.66), (9.8, 0.42), (11.0, 0.10), (15.0, 0.07), (15.95, 0.11)])
pod_out = curve([(8.9, 1.24), (9.5, 1.31), (10.3, 1.25), (11.2, 1.14), (13.7, 1.10), (15.95, 0.95)])
pod_top = curve([(8.9, 2.30), (9.8, 2.44), (11.0, 2.50), (13.7, 2.44), (15.95, 2.32)])
pod_low = curve([(8.9, 1.28), (9.4, 1.12), (11.0, 1.08), (12.4, 1.16), (13.7, 1.26), (15.95, 1.48)])
pod_power = line([(8.9, 2.9), (12.0, 3.0), (15.95, 2.0)])
POD_END = 15.95

LEX = [(3.05, 0.50), (3.3, 0.58), (3.6, 0.69), (4.0, 0.82), (4.4, 0.91), (4.8, 0.97), (5.7, 1.03), (6.6, 1.19), (7.6, 1.36), (8.75, 1.36), (10.2, 1.28), (11.4, 1.05)]
lex_y = curve([(3.05, 2.20), (3.35, 2.24), (5.0, 2.32), (8.0, 2.40), (10.2, 2.41), (11.4, 2.42)])

WING_LE = [(1.0, 8.62), (1.36, 8.75), (5.5, 10.85)]
WING_TE = [(1.0, 12.90), (5.5, 12.68)]
WING_FLAP_LINE = [(1.0, 12.02), (5.5, 12.12)]
WING_SLAT_LINE = [(1.36, 9.62), (5.5, 11.27)]
SLAT_BREAK, AILERON_FROM, WING_TIP, FLAP_FROM = 4.10, 3.78, 5.5, 1.17
STAB_LE = [(1.0, 13.80), (3.18, 16.12)]
STAB_TE = [(1.0, 16.18), (2.70, 17.07), (3.18, 16.80)]
FIN_ROOT, FIN_TIP = (0.98, 2.42), (1.80, 4.67)  # w, y.
FIN_HEIGHT = math.hypot(FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1])
FIN_LE = [(0.0, 11.95), (FIN_HEIGHT, 14.08)]
FIN_TE = [(0.0, 14.75), (FIN_HEIGHT, 15.15)]
RUDDER_LINE = [(0.0, 14.05), (1.52, 14.56)]
RUDDER_FROM, RUDDER_TO = 0.06, 1.52

NOSE_DOOR = [(0.0, 3.80), (0.27, 3.80), (0.27, 5.58), (0.0, 5.58)]  # w, s.
MAIN_DOORS = [
    [(0.30, 10.42), (0.68, 10.42), (0.68, 12.20), (0.30, 12.20)],
    [(0.68, 10.95), (1.06, 10.95), (1.06, 12.20), (0.68, 12.20)],
    [(0.68, 10.42), (1.06, 10.42), (1.06, 10.95), (0.68, 10.95)],
]

wing_y = line([(1.0, 2.43), (5.5, 2.20)])


def body_section(s, count):
    """Right half, from the top over the edge to the bottom."""
    top, w, y, low = body_top(s), body_w(s), body_edge(s), body_low(s)
    points = []
    for i in range(count + 1):
        angle = math.pi / 2 * i / count
        points.append(at(w * math.sin(angle) ** (2.0 / crown(s)) if i else 0.0, y + (top - y) * math.cos(angle), s))
    for i in range(1, count + 1):
        angle = math.pi / 2 * i / count
        points.append(at(w * math.cos(angle) ** 0.85 if i < count else 0.0, y + (low - y) * math.sin(angle) ** 0.85, s))
    return points


def pod_section(s, count, size=1.0, lean=0.0):
    """All around, clockwise from the inside as seen from behind. `lean` moves the top backwards."""
    a, b, top, low = pod_in(s), pod_out(s), pod_top(s), pod_low(s)
    power = 2.0 / pod_power(s)
    points = []
    for i in range(count):
        angle = 2 * math.pi * i / count
        c, d = -math.cos(angle), math.sin(angle)
        x = (a + b) / 2 + size * (b - a) / 2 * math.copysign(abs(c) ** power, c)
        y = (top + low) / 2 + size * (top - low) / 2 * math.copysign(abs(d) ** power, d)
        points.append(at(x, y, s + lean * (low - y) / (top - low)))
    return points


# --- Paint --------------------------------------------------------------------------------------------------------------

COLORS = {
    "grey": (136, 143, 149),  # Above; the paint below is lighter.
    "pale": (160, 166, 171),
    "nose": (126, 132, 138),
    "line": (112, 118, 124),
    "seam": (84, 90, 96),
    "mark": (76, 82, 88),
    "worn": (127, 134, 140),
    "walk": (108, 114, 120),
    "black": (24, 25, 27),
    "slime": (150, 156, 128),
}


def plan(sheet, under):
    sides = (1,) if under else (1, -1)
    sheet.fill([(-6.2, -0.2), (6.2, -0.2), (6.2, 17.4), (-6.2, 17.4)], "pale" if under else "grey")
    both = lambda points: [[(side * w, s) for w, s in points] for side in sides]
    for one in both([(0.0, -0.1), (0.7, -0.1), (0.7, 1.95), (0.0, 1.95)]):
        sheet.fill(one, "nose")
    thin, wide = 0.012, 0.022
    for one in both([(0.0, 1.95), (0.7, 1.95)]):
        sheet.stroke(one, wide, "seam")
    if under:
        for s in (2.9, 6.6, 7.9, 9.7):
            sheet.stroke([(0.0, s), (0.62, s)], thin, "line")
        for s in (10.3, 12.4, 13.6, 14.9):
            sheet.stroke([(0.0, s), (1.2, s)], thin, "line")
        for w in (0.20, 1.10):
            sheet.stroke([(w, 12.4), (w, 15.9)], thin, "line")
        for outline in (NOSE_DOOR, *MAIN_DOORS):
            sheet.stroke(outline, wide, "seam", closed=True)
    else:
        # Black against glare in front of the windshield; dark strips to walk on.
        sheet.fill([(-0.20, 1.98), (0.20, 1.98), (0.30, 3.05), (-0.30, 3.05)], "black")
        for one in both([(0.62, 5.0), (0.92, 5.0), (1.12, 6.7), (1.24, 8.6), (0.66, 8.6)]):
            sheet.fill(one, "walk")
        for s in (7.0, 7.75, 9.9, 11.4, 12.6, 13.7, 14.9):
            for side in sides:
                sheet.stroke([(0.0, s), (side * 1.15, s)], thin, "line")
        for w in (0.22, 0.62, 1.12):
            for one in both([(w, 9.0), (w, 15.9)]):
                sheet.stroke(one, thin, "line")
        for one in both([(0.45, 9.95), (0.98, 9.95), (0.98, 10.7), (0.62, 10.85), (0.45, 10.7)]):
            sheet.stroke(one, thin, "seam", closed=True)
        for side in sides:  # Air outlets of the ducts, in front of the wing.
            for i in range(4):
                sheet.stroke([(side * 0.70, 8.72 + 0.07 * i), (side * 1.12, 8.72 + 0.07 * i)], 0.03, "black")
        sheet.stroke([(-0.13, 6.75 + 0.9), (0.13, 7.65), (0.13, 8.25), (-0.13, 8.25)], thin, "seam", closed=True)
        # The refuelling probe lies under a door on the right of the nose.
        sheet.stroke([(0.18, 2.10), (0.44, 2.10), (0.47, 3.6), (0.32, 3.6)], wide, "seam", closed=True)
    leading, trailing = line(WING_LE), line(WING_TE)
    for part in (0.40, 0.60):
        for one in both([(w, leading(w) + (trailing(w) - leading(w)) * part) for w in (1.4, 5.45)]):
            sheet.stroke(one, thin, "line")
    for one in both(WING_SLAT_LINE) + both(WING_FLAP_LINE):
        sheet.stroke(one, wide, "seam")
    for w in (FLAP_FROM, AILERON_FROM, WING_TIP):
        for one in both([(w, line(WING_FLAP_LINE)(w)), (w, trailing(w))]):
            sheet.stroke(one, wide, "seam")
    # The outer wing folds up for the carrier.
    for one in both([(SLAT_BREAK, leading(SLAT_BREAK)), (SLAT_BREAK, 12.10)]):
        sheet.stroke(one, wide, "seam")
    # Dust and wear: short streaks in the wind, the same ones each time.
    seed = 11
    for _ in range(420):
        seed = (seed * 1103515245 + 12345) % 2**31
        w = (seed % 10007) / 10007 * 11.4 - 5.7
        seed = (seed * 1103515245 + 12345) % 2**31
        s = 4.0 + (seed % 10007) / 10007 * 12.5
        if (seed >> 8) % 3 == 0:
            sheet.stroke([(w, s), (w, s + 0.15 + (seed >> 12) % 40 / 100)], 0.008, "line" if under else "worn")
    if not under:
        sheet.star((-3.35, 11.05), 0.40, "mark", "grey")
        sheet.text((2.35, 10.95), 0.50, "NAVY", "mark")


def profile(sheet, left):
    """The side view. On the right side the nose points to the right, so that letters read forwards."""
    along = (lambda s: s) if left else (lambda s: -s)
    place = lambda s, y: (along(s), -y)
    sheet.fill([place(s, y) for s, y in ((-0.5, 0), (17.4, 0), (17.4, 4.9), (-0.5, 4.9))], "grey")
    # Lighter from a wavy line downwards.
    sheet.fill([place(*p) for p in ((-0.5, 0), (17.4, 0), (17.4, 1.9), (14, 1.95), (9.0, 1.85), (6.0, 1.98), (3.0, 1.85), (-0.5, 1.8))], "pale")
    sheet.fill([place(*p) for p in ((-0.1, 1.2), (1.95, 1.2), (1.95, 2.6), (-0.1, 2.6))], "nose")
    sheet.stroke([place(1.95, 1.2), place(1.95, 2.6)], 0.022, "seam")
    thin, wide = 0.012, 0.022
    for s in (4.6, 6.95, 7.75, 8.25):
        sheet.stroke([place(s, 1.4), place(s, 2.05)], thin, "line")
    sheet.stroke([place(1.95, 1.95), place(8.2, 1.95)], thin, "line")
    for s in (10.4, 12.4, 13.65, 14.95):
        sheet.stroke([place(s, 1.1), place(s, 2.4)], thin, "line")
    # Gun gas vents, boarding ladder, formation lights.
    for i in range(3):
        sheet.fill([place(2.10 + 0.14 * i, 2.30), place(2.18 + 0.14 * i, 2.30), place(2.18 + 0.14 * i, 2.42), place(2.10 + 0.14 * i, 2.42)], "seam")
    for low, high in ((2.55, 3.35), (13.75, 14.55)):
        y = 2.12 if low < 5 else 2.0
        sheet.fill([place(low, y), place(high, y), place(high, y + 0.07), place(low, y + 0.07)], "slime")
    fin = lambda h, s: (s, FIN_ROOT[1] + (FIN_TIP[1] - FIN_ROOT[1]) * h / FIN_HEIGHT)
    sheet.stroke([place(*fin(h, s)) for h, s in RUDDER_LINE], wide, "seam")
    sheet.stroke([place(*fin(RUDDER_TO, 14.56)), place(*fin(RUDDER_TO, 15.1))], wide, "seam")
    for part in (0.33, 0.66):
        h = FIN_HEIGHT * part
        sheet.stroke([place(*fin(h, line(FIN_LE)(h))), place(*fin(h, 14.6))], thin, "line")
    sheet.fill([place(*fin(1.72, 14.2)), place(*fin(1.72, 14.75)), place(*fin(1.80, 14.75)), place(*fin(1.80, 14.2))], "slime")
    sheet.star(place(7.35, 1.72), 0.17, "mark", "pale")
    start = lambda s, size: s if left else s + size
    sheet.text(place(start(9.35, 1.0), 1.72), 0.26, "NAVY", "mark")
    sheet.text(place(start(1.1, 0.6), 2.12), 0.30, "201", "mark")
    sheet.text(place(start(13.10, 1.1), 3.62), 0.50, "CV", "mark")
    sheet.text(place(start(13.02, 0.6), 2.78), 0.16, "VFA 81", "mark")


def sheets(detail):
    scale = 114.0
    top = Sheet((2048, 1408), scale, (-0.15, -1408 / scale / 2), COLORS)
    plan(Turned(top), False)
    under = Sheet((2048, 704), scale, (-0.15, -0.1), COLORS)
    plan(Turned(under), True)
    left = Sheet((2048, 560), scale, (-0.15, -4.85), COLORS)
    profile(left, True)
    right = Sheet((2048, 560), scale, (-17.6, -4.85), COLORS)
    profile(right, False)
    return af.wrapped({"top": top, "under": under, "left": left, "right": right}, detail, ORIGIN_S)


FROM_ABOVE = lambda p: (p[0], p[2] + ORIGIN_S)


BRAKE = [(0.36, 11.85), (0.24, 13.35), (-0.24, 13.35), (-0.36, 11.85)]  # w, s.


def canopy_outline(detail=0):
    half = [(0.0, 3.02), (0.18, 3.07), (0.32, 3.22), (0.43, 3.65), (0.49, 4.4), (0.505, 5.1), (0.47, 5.8), (0.35, 6.3), (0.0, 6.55)]
    half = af.smooth_outline(half, detail)
    return half + [(-w, s) for w, s in half[-2:0:-1]]


def build(detail, report):
    fine = {0: 1.0, 1: 0.55, 2: 0.32}[detail]
    count = lambda n, least=1: max(round(n * fine), least)
    made = af.Assembly(af.materials(glass=(0.30, 0.31, 0.32)), sheets(detail))
    fixed = Shape()

    # --- Fuselage
    stations = [0.0, 0.04, 0.12, 0.28, 0.5, 0.85, 1.3, 1.95] + spread(2.5, 8.5, count(18, 7)) + spread(8.5, 14.6, count(12, 5))[1:]
    fore = Shape()
    fore.rings([body_section(s, count(9, 4)) for s in stations], "skin")
    fore += fore.mirrored()

    lex = Shape()
    rows = []
    edge = line(LEX)
    for s in af.with_breaks(spread(LEX[0][0], LEX[-1][0], count(14, 7)), [s for s, _ in LEX]):
        y, w = lex_y(s), edge(s)
        inside = min(body_w(s) - 0.025, w - 0.04)  # Between the skin and the wall of the cockpit.
        rows.append([at(inside, y + 0.08, s), at(mix((inside,), (w,), 0.45)[0], y + 0.05, s), at(w, y, s), at(inside, y - 0.10, s)])
    lex.rings(rows, "skin")

    around = {0: 32, 1: 18, 2: 12}[detail]
    lean = 0.22
    pods = [(s, lean * max(0.0, 1 - (s - 8.9) / 1.2)) for s in [8.9, 9.05, 9.25, 9.5, 9.9] + spread(10.3, POD_END, count(12, 5))]
    pod = Shape()
    pod.rings([pod_section(s, around, 1.0, by) for s, by in pods], "skin", closed=True)
    # Duct: from the lip inwards to the face of the engine.
    lip = pod_section(8.9, around, 1.0, lean)
    ducts = [[add(p, (0, 0, back)) for p in pod_section(8.9 + 0.3 * back, around, size, lean)] for size, back in ((0.95, 0.03), (0.90, 0.5), (0.80, 1.05))]
    pod.rings([ducts[0], lip], "skin", closed=True)
    tube = Shape()
    tube.rings(ducts, "duct", closed=True)
    pod += tube.reversed()
    pod.fan(ducts[-1][::-1], "dark")
    pod.fan(ducts[-1], "dark")

    # The plate between fuselage and inlet, which keeps the slow air near the skin out of the engine.
    splitter = Shape()
    plate = lambda w: [at(w, 2.20, 8.00), at(w, 1.42, 8.22), at(w, 1.36, 9.20), at(w, 2.26, 9.20)]
    outer, inner = plate(0.685), plate(0.665)
    splitter.fan(outer[::-1], "skin")
    splitter.fan(inner, "skin")
    for i in range(4):
        splitter.quad(inner[i], outer[i], outer[(i + 1) % 4], inner[(i + 1) % 4], "skin")
        splitter.quad(inner[i], inner[(i + 1) % 4], outer[(i + 1) % 4], outer[i], "skin")
    pod += splitter

    # --- Doors, cut from the skin
    down = (0.0, -1.0, 0.0)
    half, start, stop = NOSE_DOOR[1][0], NOSE_DOOR[0][1], NOSE_DOOR[2][1]
    for side, name in ((1, "Door_Nose_R"), (-1, "Door_Nose_L")):
        outline = NOSE_DOOR if side > 0 else [(-w, s) for w, s in NOSE_DOOR[::-1]]
        leaf = (name, at(side * half, 1.50, start), at(side * half, 1.50, stop), side * 95.0)
        made.opening(fore, [outline], FROM_ABOVE, down, (0.0, 0.62, 0.0), [leaf], "gear")
    leaves = [
        ("Door_Inner_R", at(0.30, 1.10, 10.42), at(0.30, 1.10, 12.20), -92.0),
        ("Door_Outer_R", at(1.06, 1.24, 10.95), at(1.06, 1.24, 12.20), 105.0),
        ("Door_Front_R", at(0.68, 1.09, 10.42), at(1.06, 1.09, 10.42), 84.0),
    ]
    made.opening(pod, MAIN_DOORS, FROM_ABOVE, down, (0.0, 0.52, 0.0), leaves, "gear")
    fixed.triangles += lex.triangles + lex.mirrored().triangles + pod.triangles + pod.mirrored().triangles

    # --- Nozzles
    middle = lambda s: ((pod_in(POD_END) + pod_out(POD_END)) / 2, 1.90, s - ORIGIN_S)
    circle = lambda s, r: [
        add(middle(s), (-r * math.cos(2 * math.pi * i / around), r * math.sin(2 * math.pi * i / around), 0.0)) for i in range(around)
    ]
    nozzle = Shape()
    nozzle.rings([pod_section(POD_END, around), circle(POD_END + 0.03, 0.415)], "metal", closed=True)
    nozzle.rings([circle(s, r) for s, r in ((15.98, 0.415), (16.2, 0.40), (16.45, 0.355), (16.66, 0.305))], "nozzle", closed=True)
    inside = Shape()
    inside.rings([circle(s, r) for s, r in ((16.66, 0.305), (16.66, 0.285), (16.3, 0.30), (15.6, 0.40), (14.7, 0.38))][1:], "hot", closed=True)
    nozzle.rings([circle(16.66, 0.305), circle(16.662, 0.285)], "nozzle", closed=True)
    nozzle += inside
    nozzle.fan(circle(14.7, 0.38)[::-1], "dark")
    nozzle += af.flame_holder(middle(14.95), 0.36, around)
    fixed.triangles += nozzle.triangles + nozzle.mirrored().triangles

    # --- Wings and tails
    wing = Wing(WING_LE, WING_TE, line([(1.0, 0.050), (5.5, 0.035)]), lambda h, s, up: at(h, wing_y(h) + up, s), detail)
    flat = wing.panel(1.0, 1.36, None, WING_FLAP_LINE)
    flat += wing.panel(1.36, WING_TIP, WING_SLAT_LINE, WING_FLAP_LINE)
    flat += wing.panel(1.0, FLAP_FROM, WING_FLAP_LINE, None)
    fixed.triangles += flat.triangles + flat.mirrored().triangles
    gap = 0.001
    ahead = lambda points, by: [(h, s + by) for h, s in points]
    movers = {
        "Leading_Flap": wing.panel(1.36 + gap, WING_TIP - gap, None, ahead(WING_SLAT_LINE, -gap)),
        "Flap": wing.panel(FLAP_FROM + gap, AILERON_FROM - gap, ahead(WING_FLAP_LINE, gap), None),
        "Aileron": wing.panel(AILERON_FROM + gap, WING_TIP - gap, ahead(WING_FLAP_LINE, gap), None),
    }
    stab = Wing(STAB_LE, STAB_TE, 0.045, lambda h, s, up: at(h, 1.92 - 0.035 * (h - 1.0) + up, s), detail)
    movers["Stabilator"] = stab.panel(1.04, 3.18)
    fin_up = unit((FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1], 0.0))
    fin_out = (fin_up[1], -fin_up[0], 0.0)
    on_fin = lambda h, s, up: add(add(at(FIN_ROOT[0], FIN_ROOT[1], s), fin_up, h), fin_out, up)
    fin = Wing([(-0.2, 11.77)] + FIN_LE, [(-0.2, 14.75)] + FIN_TE, 0.04, on_fin, detail)
    upright = fin.panel(-0.2, RUDDER_FROM)
    upright += fin.panel(RUDDER_FROM, RUDDER_TO, None, RUDDER_LINE)
    upright += fin.panel(RUDDER_TO, FIN_HEIGHT)
    fixed.triangles += upright.triangles + upright.mirrored().triangles
    movers["Rudder"] = fin.panel(RUDDER_FROM + gap, RUDDER_TO - gap, ahead(RUDDER_LINE, gap), None)

    # Launch rails at the wing tips, with the lights on them.
    sides = {0: 12, 1: 8, 2: 5}[detail]
    tip_y = wing_y(WING_TIP)
    rail = Shape()
    shape = lambda s, w, h: [at(5.605 + a * w, tip_y + b * h, s) for a, b in ((-1, 0), (-0.8, 1), (0.8, 1), (1, 0), (0.8, -1), (-0.8, -1))]
    rows = [shape(10.35, 0.02, 0.02), shape(10.65, 0.105, 0.06), shape(12.45, 0.105, 0.06), shape(12.70, 0.04, 0.03)]
    rail.rings(rows, "skin", closed=True)
    rail.fan(rows[-1][::-1], "skin")
    rail.fan(rows[0], "skin")
    fixed.triangles += rail.triangles + rail.mirrored().triangles
    for side, paint in ((1, "green"), (-1, "red")):
        light = box(at(5.58, tip_y + 0.055, 11.25), at(5.64, tip_y + 0.085, 11.45), paint)
        fixed.triangles += (light if side > 0 else light.mirrored()).triangles

    # Between the nozzles, and the arresting hook stowed below.
    tail = Shape()
    rows = []
    for s, w, low, high in ((13.6, 0.12, 1.45, 2.42), (15.4, 0.12, 1.62, 2.28), (16.2, 0.09, 1.75, 2.10), (16.62, 0.03, 1.88, 1.96)):
        rows.append([at(0.0, high, s), at(w, high - 0.03, s), at(w, low + 0.03, s), at(0.0, low, s)])
    tail.rings(rows, "skin")
    tail.fan(rows[-1][::-1], "skin")
    fixed.triangles += tail.triangles + tail.mirrored().triangles
    made.others["Hook"] = af.arresting_hook(at(0.0, 1.30, 13.3), at(0.0, 1.48, 15.86), sides, striped=True)
    # The speed brake between the fins.
    top = body_top(BRAKE[0][1])
    made.opening(fore, [BRAKE], FROM_ABOVE, (0.0, 1.0, 0.0), (0.0, -0.10, 0.0), [("Speed_Brake", at(-0.3, top, BRAKE[0][1]), at(0.3, top, BRAKE[0][1]), -60.0)], "brake")
    shape, *rest = made.others["Speed_Brake"]
    shape += rod(at(0.0, body_top(BRAKE[0][1] + 0.5) - 0.02, BRAKE[0][1] + 0.5), at(0.0, top - 0.85, BRAKE[0][1] + 0.45), 0.04, "metal", sides)
    made.others["Speed_Brake"] = (shape, *rest)

    # --- Canopy
    hole = canopy_outline(detail)
    fore.cut(hole, FROM_ABOVE, (0.0, 1.0, 0.0))
    fixed.triangles += fore.triangles

    def skin_y(w, s):
        """The height of the upper skin."""
        part = min(abs(w) / body_w(s), 1.0)
        return body_edge(s) + (body_top(s) - body_edge(s)) * math.sqrt(1.0 - part ** crown(s))

    # Behind the opening: a dark tub under the cockpit that the game builds.
    tub = Shape()
    upper = [at(w, skin_y(w, s), s) for w, s in hole]
    longer = lambda s: 4.75 + (s - 4.75) * 1.12
    wide = [at(w * 1.10, min(skin_y(w, s) - 0.25, 2.35), longer(s)) for w, s in hole]
    lower = [at(w * 1.10, 1.98, longer(s)) for w, s in hole]
    tub.rings([upper, wide, lower], "dark", closed=True)
    tub.fan(lower[::-1], "dark")
    fixed.triangles += tub.triangles + tub.reversed().triangles
    glass_top = curve([(3.02, 2.655), (3.6, 2.88), (4.1, 3.09), (4.65, 3.29), (5.2, 3.39), (5.8, 3.36), (6.4, 3.22), (6.9, 3.10)])
    # The frame of the glass reaches further back than the opening, over the hump of the spine.
    half_w = curve(sorted((s, w) for w, s in canopy_outline(2) if w >= 0 and s < 6.0) + [(6.4, 0.38), (6.95, 0.27)])
    near = sorted((s, w) for w, s in hole if w >= 0 and s < 3.7)
    half_w = lambda s, far=half_w, close=line(near): close(s) if s < near[-1][0] else far(s)
    rows = []
    n = count(14, 6)
    for s in af.with_breaks([s for s, _ in near] + spread(near[-1][0], 6.95, count(20, 8))[1:], [4.62]):
        w = max(half_w(s), 0.004)
        base = skin_y(w, s)
        top = max(glass_top(s), base + 0.002)
        row = []
        for i in range(n + 1):
            angle = math.pi * i / n
            x = -math.cos(angle)
            row.append(at(w * math.copysign(abs(x) ** 0.92, x), base + (top - base) * math.sin(angle) ** 0.85, s))
        rows.append((s, row))
        if s == 4.62:
            bow = [at(w * math.copysign(abs(math.cos(a)) ** 0.92, -math.cos(a)), base + (top - base) * math.sin(a) ** 0.85, s) for a in spread(0.0, math.pi, count(30, 6))]
    # The windshield in front of the bow stays, the rest opens.
    windshield = [row for s, row in rows if s <= 4.62]
    opens = [row for s, row in rows if s >= 4.62]
    fixed.rings(windshield, "glass")
    glass = Shape()
    glass.rings(opens, "glass")
    glass.fan(opens[-1], "frame")
    glass.fan(opens[-1][::-1], "frame")
    if detail < 2:
        sides_of = 6 if detail == 0 else 4
        left, right = ([row[i] for row in windshield] for i in (0, -1))
        fixed += af.tube(left[::-1] + right[1:], 0.022, "frame", sides_of)
        fixed += af.tube(bow, 0.022, "frame", sides_of, across=(0.0, 0.0, 1.0))
        for i in (0, -1):
            glass += af.tube([row[i] for row in opens], 0.022, "frame", sides_of, across=(0.0, 1.0, 0.0))
        for bow in [bow, rows[-1][1]]:
            glass += af.tube(bow, 0.022, "frame", sides_of, across=(0.0, 0.0, 1.0))
    made.parts["Canopy"] = glass

    # --- Landing gear
    # Nose: forward into its bay, straight up. Two wheels and the bar that hooks on the catapult.
    pivot = at(0.0, 1.70, 5.42)
    axle = at(0.0, 0.28, 5.48)
    leg = rod(pivot, mix(pivot, axle, 0.60), 0.070, "white", sides)
    leg += rod(mix(pivot, axle, 0.55), axle, 0.045, "metal", sides)
    pair = rod(add(axle, (-0.24, 0, 0)), add(axle, (0.24, 0, 0)), 0.03, "metal", sides)  # It turns with the wheels.
    if detail < 2:
        leg += rod(mix(pivot, axle, 0.50), add(pivot, (0, -0.06, -0.22)), 0.035, "white", sides)
        pair += rod(add(axle, (0, 0.10, -0.06)), add(axle, (0, 0.62, -0.11)), 0.020, "metal", sides)
        leg += rod(add(mix(pivot, axle, 0.42), (0, 0, -0.06)), add(mix(pivot, axle, 0.42), (0, 0, -0.15)), 0.07, "metal", sides)
    made.parts["Gear_Nose"] = leg
    for x in (-0.16, 0.16):
        pair += af.wheel(add(axle, (x, 0, 0)), (1.0, 0.0, 0.0), 0.28, 0.165, detail)
    made.parts["Wheel_Nose"] = pair
    made.gear.append(("Gear_Nose", pivot, turn_about((1, 0, 0), math.radians(97.0))))
    made.gear.append(("Wheel_Nose", axle, (0, 0, 0, 1)))
    # Main: a bent leg with the wheel on an arm behind it. It swings backwards while the wheel turns flat.
    pivot = at(0.98, 1.50, 10.62)
    knee = at(1.28, 0.70, 10.60)
    axle = at(1.555, 0.375, 10.90)
    end = add(axle, (-0.17, 0.0, 0.0))
    leg = rod(pivot, knee, 0.085, "white", sides, 0.07)
    leg += rod(knee, end, 0.062, "white", sides)
    leg += rod(end, add(axle, (0.08, 0, 0)), 0.045, "metal", sides)
    if detail < 2:
        leg += rod(add(end, (0, 0.06, -0.05)), add(pivot, (0.02, -0.12, 0.10)), 0.036, "metal", sides)
        leg += rod(mix(pivot, knee, 0.45), add(pivot, (-0.42, -0.02, 0.0)), 0.035, "white", sides)
    made.parts["Gear_Main_R"] = leg
    made.parts["Wheel_Main_R"] = af.wheel(axle, (1.0, 0.0, 0.0), 0.375, 0.27, detail)
    stowed = at(0.70, 1.43, 11.74)
    turn = turn_to(sub(axle, pivot), (1.0, 0.0, 0.0), sub(stowed, pivot), (0.0, -1.0, 0.0))
    made.gear.append(("Gear_Main_R", pivot, turn))
    where = turned(axle, turn, pivot)
    direction = turned((1.0, 0.0, 0.0), turn)
    if report:
        print("# main wheel stowed at", [round(v, 3) for v in where], "axle", [round(v, 3) for v in direction], file=sys.stderr)
    # What is left of the axle's direction is taken by the wheel.
    q = turn_to(direction, sub(stowed, pivot), (0.0, -1.0, 0.0), sub(stowed, pivot))
    back = (-turn[0], -turn[1], -turn[2], turn[3])
    made.gear.append(("Wheel_Main_R", axle, (*turned(q[:3], back), q[3])))

    model = made.finish(fixed, movers)
    if report:
        low = add(on_fin(0, line(RUDDER_LINE)(RUDDER_FROM), 0), fin_up, RUDDER_FROM)
        high = add(on_fin(0, line(RUDDER_LINE)(RUDDER_TO), 0), fin_up, RUDDER_TO)
        flap = line(WING_FLAP_LINE)
        slat = line(WING_SLAT_LINE)
        # Degrees for elevator, aileron, rudder, trailing and leading flaps at full travel.
        made.describe(
            {
                "Leading_Flap": (at(1.36, wing_y(1.36), slat(1.36)), at(5.5, wing_y(5.5), slat(5.5)), (0, 0, 0, 0, 1)),
                "Flap": (at(FLAP_FROM, wing_y(FLAP_FROM), flap(FLAP_FROM)), at(AILERON_FROM, wing_y(AILERON_FROM), flap(AILERON_FROM)), (0, 8, 0, 1, 0)),
                "Aileron": (at(AILERON_FROM, wing_y(AILERON_FROM), flap(AILERON_FROM)), at(5.5, wing_y(5.5), flap(5.5)), (0, 25, 0, 0.93, 0)),
                "Stabilator": (at(1.0, 1.92, 15.35), at(3.1, 1.92 - 0.035 * 2.1, 15.35), (-24, 7, 0, 0, 0)),
                "Rudder": (low, high, (0, 0, 30, 0, 0)),
            }
        )
    return model


if __name__ == "__main__":
    af.main(sys.argv, __doc__, "f18c", build)
