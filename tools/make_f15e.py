#!/usr/bin/env python3
"""Builds the 3D model of the F-15E in three levels of detail, and prints its moving parts for aircraft.cfg.

usage: python3 tools/make_f15e.py FOLDER

Outlines were measured on a public drawing and fitted to the published length, span and height; docs/reference/F15E.md has the
sources and says what is estimated. Needs nothing beyond Python 3 and takes about a second.
"""

import math
import sys

import airframe as af
from airframe import Shape, Sheet, Turned, Wing, add, box, curve, line, mix, rod, spread, sub, turn_about, turn_to, turned, unit

ORIGIN_S = 10.75  # Metres behind the nose tip: 0.8 m ahead of the main wheels.


def at(w, y, s):
    return (w, y, s - ORIGIN_S)


# --- Outlines: s, then half width w or height y -----------------------------------------------------------------------

# The body that runs from the nose over the cockpit and the spine to between the engines.
body_top = curve([(0, 1.87), (0.3, 2.02), (0.65, 2.15), (1.23, 2.37), (1.82, 2.55), (2.4, 2.67), (3.2, 2.82), (5.0, 2.88), (6.4, 3.00), (7.4, 3.20), (8.2, 3.24), (9.2, 3.15), (10.0, 3.00), (11.2, 2.84), (13.0, 2.72), (16.0, 2.66), (17.4, 2.45)])
body_w = curve([(0, 0.0), (0.28, 0.18), (0.85, 0.33), (1.42, 0.46), (1.99, 0.57), (2.56, 0.645), (3.1, 0.685), (3.7, 0.71), (8.0, 0.71), (9.5, 0.62), (11.5, 0.46), (13.5, 0.24), (17.4, 0.12)])
body_edge = curve([(0, 1.87), (1.9, 2.05), (3.7, 2.17), (8.0, 2.20), (17.4, 2.10)])
body_low = curve([(0, 1.87), (0.3, 1.75), (0.65, 1.69), (1.23, 1.61), (1.82, 1.53), (2.7, 1.46), (5.9, 1.41), (8.0, 1.40), (13.0, 1.42), (17.4, 1.75)])
# How square the upper half is: full beside the crew, behind the cockpit a hump on wide shoulders.
crown = line([(0.0, 2.0), (1.9, 2.0), (3.4, 3.0), (7.0, 3.0), (8.2, 1.7), (12.0, 1.3), (17.4, 1.6)])

# One engine with its air duct: inner and outer side, top and bottom, and how square its section is.
pod_in = curve([(7.6, 0.80), (8.6, 0.74), (9.6, 0.50), (11.0, 0.20), (13.0, 0.08), (17.3, 0.14)])
pod_out = curve([(7.6, 1.47), (8.4, 1.60), (9.2, 1.66), (14.0, 1.66), (15.5, 1.52), (16.5, 1.34), (17.3, 1.19)])
pod_top = curve([(7.6, 2.54), (8.6, 2.66), (9.6, 2.70), (13.0, 2.68), (16.0, 2.68), (17.3, 2.47)])
pod_low = curve([(7.6, 1.36), (14.0, 1.34), (16.0, 1.35), (17.3, 1.42)])
pod_power = line([(7.6, 9.0), (10.0, 6.0), (14.0, 4.0), (17.3, 2.0)])
POD_START, POD_END = 7.6, 17.3
PYLON_W = 3.03
RAMP = 1.85  # The upper lip of the inlet is this far ahead of the lower one.

WING_LE = [(1.5, 8.94), (6.52, 14.14)]
WING_TE = [(1.5, 15.19), (3.96, 15.19), (5.63, 15.56), (5.86, 15.62), (6.52, 14.58)]
FLAP_LINE = [(2.05, 14.54), (3.96, 14.54)]
AILERON_LINE = [(3.96, 14.54), (5.60, 15.12)]
FLAP_FROM, AILERON_FROM, AILERON_TO, WING_TIP = 2.05, 3.96, 5.60, 6.52
STAB_LE = [(1.80, 16.05), (2.72, 17.14), (2.90, 16.93), (4.07, 18.47), (4.31, 18.80)]
STAB_TE = [(1.80, 18.90), (3.96, 19.43), (4.31, 19.05)]
FIN_ROOT, FIN_TIP = (1.64, 2.55), (1.64, 5.55)  # w, y.
FIN_HEIGHT = math.hypot(FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1])
FIN_LE = [(0.0, 15.90), (FIN_HEIGHT, 18.24)]
FIN_TE = [(0.0, 18.92), (FIN_HEIGHT, 19.07)]
RUDDER_LINE = [(0.0, 18.12), (2.55, 18.64)]
RUDDER_FROM, RUDDER_TO = 0.10, 2.55

NOSE_DOOR = [(0.0, 4.12), (0.25, 4.12), (0.25, 6.32), (0.0, 6.32)]  # w, s.
MAIN_DOORS = [[(w0, 9.70), (w1, 9.70), (w1, 11.78), (w0, 11.78)] for w0, w1 in ((0.72, 1.17), (1.17, 1.62))]

wing_y = line([(1.5, 2.50), (6.52, 2.28)])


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
    """All around, clockwise from the inside as seen from behind. The top is `lean` ahead of the bottom."""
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
    "grey": (82, 88, 94),
    "nose": (74, 80, 86),
    "line": (66, 71, 77),
    "seam": (54, 59, 64),
    "mark": (30, 33, 36),
    "pale": (112, 118, 122),
    "worn": (90, 96, 101),
    "metal": (120, 118, 112),
    "black": (22, 23, 25),
    "slime": (132, 140, 112),
}


def plan(sheet, under):
    sides = (1,) if under else (1, -1)
    sheet.fill([(-7.0, -0.2), (7.0, -0.2), (7.0, 19.8), (-7.0, 19.8)], "grey")
    both = lambda points: [[(side * w, s) for w, s in points] for side in sides]
    thin, wide = 0.013, 0.024
    for one in both([(0.0, -0.1), (0.8, -0.1), (0.8, 2.62), (0.0, 2.62)]):
        sheet.fill(one, "nose")
    for one in both([(0.0, 2.62), (0.8, 2.62)]):
        sheet.stroke(one, wide, "seam")
    # Bare metal around the engines.
    for one in both([(0.10, 15.6), (1.30, 15.6), (1.30, 17.4), (0.10, 17.4)]):
        sheet.fill(one, "metal")
    for s in (15.6, 16.1, 16.6, 17.0):
        for one in both([(0.10, s), (1.3, s)]):
            sheet.stroke(one, thin, "seam")
    if under:
        for s in (3.6, 7.0, 8.4, 9.4, 12.2, 13.4, 14.6):
            sheet.stroke([(0.0, s), (1.6, s)], thin, "line")
        for outline in (NOSE_DOOR, *MAIN_DOORS):
            sheet.stroke(outline, wide, "seam", closed=True)
        sheet.stroke([(0.18, 12.2), (0.18, 15.5)], thin, "line")
    else:
        sheet.fill([(-0.24, 2.66), (0.24, 2.66), (0.33, 3.30), (-0.33, 3.30)], "black")  # Against glare.
        for s in (8.7, 9.6, 10.6, 12.3, 13.4, 14.6):
            for side in sides:
                sheet.stroke([(0.0, s), (side * 1.62, s)], thin, "line")
        for w in (0.62, 1.60):
            for one in both([(w, 8.8), (w, 15.5)]):
                sheet.stroke(one, thin, "line")
        # The speed brake on the back, and the door of the refuelling receptacle in the left shoulder.
        sheet.stroke([(-0.40, 9.7), (0.40, 9.7), (0.34, 12.1), (-0.34, 12.1)], wide, "seam", closed=True)
        sheet.stroke([(-1.35, 9.75), (-1.05, 9.75), (-1.05, 10.35), (-1.35, 10.35)], wide, "pale", closed=True)
        for side in sides:  # Bleed air leaves here.
            for i in range(4):
                sheet.stroke([(side * 0.90, 8.05 + 0.09 * i), (side * 1.35, 8.05 + 0.09 * i)], 0.035, "black")
    leading, trailing = line(WING_LE), line(WING_TE)
    for part in (0.22, 0.42, 0.62):
        for one in both([(w, leading(w) + (trailing(w) - leading(w)) * part) for w in (2.05, 5.6)]):
            sheet.stroke(one, thin, "line")
    for one in both(FLAP_LINE) + both(AILERON_LINE):
        sheet.stroke(one, wide, "seam")
    for w, hinge in ((FLAP_FROM, 14.54), (AILERON_FROM, 14.54), (AILERON_TO, 15.12)):
        for one in both([(w, hinge), (w, trailing(w))]):
            sheet.stroke(one, wide, "seam")
    for one in both([(3.96, leading(3.96)), (3.96, 14.54)]) + both([(5.60, leading(5.60)), (5.60, 15.12)]):
        sheet.stroke(one, thin, "line")
    # Dust and wear: short streaks in the wind, the same ones each time.
    seed = 15
    for _ in range(460):
        seed = (seed * 1103515245 + 12345) % 2**31
        w = (seed % 10007) / 10007 * 12.6 - 6.3
        seed = (seed * 1103515245 + 12345) % 2**31
        s = 4.0 + (seed % 10007) / 10007 * 14.5
        if (seed >> 8) % 3 == 0:
            sheet.stroke([(w, s), (w, s + 0.15 + (seed >> 12) % 40 / 100)], 0.009, "worn")
    if not under:
        sheet.star((-4.35, 13.30), 0.36, "mark", "grey")
        sheet.text((3.75, 13.10), 0.42, "USAF", "mark")


def profile(sheet, left):
    """The side view. On the right side the nose points to the right, so that letters read forwards."""
    along = (lambda s: s) if left else (lambda s: -s)
    place = lambda s, y: (along(s), -y)
    sheet.fill([place(s, y) for s, y in ((-0.6, 0), (19.9, 0), (19.9, 5.9), (-0.6, 5.9))], "grey")
    sheet.fill([place(*p) for p in ((-0.1, 1.2), (2.62, 1.2), (2.62, 2.9), (-0.1, 2.9))], "nose")
    thin, wide = 0.013, 0.024
    sheet.stroke([place(2.62, 1.2), place(2.62, 2.9)], wide, "seam")
    for s in (3.85, 5.6, 7.0):
        sheet.stroke([place(s, 1.45), place(s, 2.6)], thin, "line")
    sheet.stroke([place(2.62, 1.66), place(6.9, 1.66)], thin, "line")
    sheet.stroke([place(3.85, 2.25), place(5.4, 2.25)], thin, "line")
    for s in (8.9, 10.4, 12.0, 13.6, 15.2):
        sheet.stroke([place(s, 1.4), place(s, 2.4)], thin, "line")
    # Bare metal around the engines, formation lights, and the muzzle of the gun in the right wing root.
    sheet.fill([place(*p) for p in ((15.7, 1.2), (17.4, 1.2), (17.4, 1.90), (15.7, 1.90))], "metal")
    for low, high, y in ((2.85, 3.70, 1.95), (8.1, 8.8, 2.10)):
        sheet.fill([place(low, y), place(high, y), place(high, y + 0.08), place(low, y + 0.08)], "slime")
    if not left:
        sheet.fill([place(*p) for p in ((8.75, 2.46), (9.15, 2.46), (9.15, 2.58), (8.75, 2.58))], "black")
    fin = lambda h, s: (s, FIN_ROOT[1] + h)
    sheet.stroke([place(*fin(h, s)) for h, s in RUDDER_LINE], wide, "seam")
    sheet.stroke([place(*fin(RUDDER_TO, 18.64)), place(*fin(RUDDER_TO, 19.05))], wide, "seam")
    for h in (0.75, 1.5, 2.25):
        sheet.stroke([place(*fin(h, line(FIN_LE)(h))), place(*fin(h, line(RUDDER_LINE)(h)))], thin, "line")
    sheet.fill([place(*fin(2.32, 17.95)), place(*fin(2.32, 18.45)), place(*fin(2.40, 18.45)), place(*fin(2.40, 17.95))], "slime")
    sheet.star(place(4.95, 1.98), 0.19, "mark", "grey")
    start = lambda s, size: s if left else s + size
    sheet.text(place(start(17.18, 0.8), 4.10), 0.52, "LN", "mark")
    sheet.text(place(start(17.05, 0.7), 3.45), 0.20, "AF 00", "mark")


def sheets(detail):
    scale = 102.0
    top = Sheet((2048, 1408), scale, (-0.15, -1408 / scale / 2), COLORS)
    plan(Turned(top), False)
    under = Sheet((2048, 704), scale, (-0.15, -0.1), COLORS)
    plan(Turned(under), True)
    left = Sheet((2048, 560), scale, (-0.15, -5.62), COLORS)
    profile(left, True)
    right = Sheet((2048, 560), scale, (-19.75, -5.62), COLORS)
    profile(right, False)
    return af.wrapped({"top": top, "under": under, "left": left, "right": right}, detail, ORIGIN_S)


FROM_ABOVE = lambda p: (p[0], p[2] + ORIGIN_S)


BRAKE = [(0.40, 9.7), (0.34, 12.1), (-0.34, 12.1), (-0.40, 9.7)]  # w, s.


def canopy_outline(detail=0):
    half = [(0.0, 3.17), (0.20, 3.32), (0.36, 3.65), (0.48, 4.10), (0.55, 4.80), (0.57, 5.60), (0.55, 6.35), (0.47, 7.00), (0.32, 7.50), (0.0, 7.82)]
    half = af.smooth_outline(half, detail)
    return half + [(-w, s) for w, s in half[-2:0:-1]]


def build(detail, report):
    fine = {0: 1.0, 1: 0.55, 2: 0.32}[detail]
    count = lambda n, least=1: max(round(n * fine), least)
    made = af.Assembly(af.materials(glass=(0.29, 0.30, 0.31)), sheets(detail))
    fixed = Shape()

    # --- Fuselage
    stations = [0.0, 0.04, 0.12, 0.28, 0.5, 0.85, 1.3, 1.95] + spread(2.62, 8.8, count(18, 7)) + spread(8.8, 17.4, count(12, 5))[1:]
    fore = Shape()
    fore.rings([body_section(s, count(9, 4)) for s in stations], "skin")
    fore += fore.mirrored()

    # The conformal tank along the outside of each air duct.
    tank = Shape()
    rows = []
    for s, w, low, high in ((7.95, 1.64, 1.86, 2.16), (8.5, 1.82, 1.62, 2.32), (9.4, 1.98, 1.47, 2.42), (10.6, 2.03, 1.44, 2.42), (14.2, 2.03, 1.44, 2.38), (15.3, 1.90, 1.56, 2.36), (16.1, 1.70, 1.82, 2.28)):
        flat = 0.22 if s < 15 else 0.12
        ring = ((1.48, high), (w - flat, high), (w - 0.06, high - 0.09), (w, (low + high) / 2 + 0.06), (w - 0.02, low + 0.16), (w - 0.10, low + 0.04), (w - flat, low), (1.48, low))
        rows.append([at(a, b, s) for a, b in ring])
    tank.rings(rows, "skin")
    tank.fan(rows[0], "skin")
    tank.fan(rows[-1][::-1], "skin")
    # The boom beside the engine, which carries fin and tailplane.
    boom = Shape()
    rows = []
    for s, a, b, low, high in ((14.2, 1.30, 1.60, 2.10, 2.50), (15.2, 1.30, 1.90, 1.98, 2.62), (16.6, 1.24, 1.90, 1.90, 2.62), (17.6, 1.20, 1.78, 1.92, 2.58), (18.92, 1.42, 1.76, 2.05, 2.56)):
        cut = 0.08
        ring = ((a, high), (b - cut, high), (b, high - cut), (b, low + cut), (b - cut, low), (a, low))
        rows.append([at(x, y, s) for x, y in ring])
    boom.rings(rows, "skin", closed=True)
    boom.fan(rows[-1][::-1], "skin")

    around = {0: 32, 1: 18, 2: 12}[detail]
    pods = [(s, RAMP * max(0.0, 1 - (s - POD_START) / 2.4)) for s in [7.6, 7.8, 8.2, 8.7, 9.3] + spread(10.0, POD_END, count(12, 5))]
    pod = Shape()
    pod.rings([pod_section(s, around, 1.0, by) for s, by in pods], "skin", closed=True)
    # Duct: from the lip inwards to the face of the engine.
    lip = pod_section(POD_START, around, 1.0, RAMP)
    ducts = [[add(p, (0, 0, back)) for p in pod_section(POD_START + 0.3 * back, around, size, RAMP * (1 - back / 3.2))] for size, back in ((0.95, 0.03), (0.92, 0.9), (0.80, 2.2))]
    pod.rings([ducts[0], lip], "skin", closed=True)
    tube = Shape()
    tube.rings(ducts, "duct", closed=True)
    pod += tube.reversed()
    pod.fan(ducts[-1][::-1], "dark")
    pod.fan(ducts[-1], "dark")

    # --- Doors, cut from the skin
    down = (0.0, -1.0, 0.0)
    half, start, stop = NOSE_DOOR[1][0], NOSE_DOOR[0][1], NOSE_DOOR[2][1]
    for side, name in ((1, "Door_Nose_R"), (-1, "Door_Nose_L")):
        outline = NOSE_DOOR if side > 0 else [(-w, s) for w, s in NOSE_DOOR[::-1]]
        leaf = (name, at(side * half, 1.45, start), at(side * half, 1.43, stop), side * 95.0)
        made.opening(fore, [outline], FROM_ABOVE, down, (0.0, 0.66, 0.0), [leaf], "gear")
    leaves = [
        ("Door_Inner_R", at(0.72, 1.33, 9.70), at(0.72, 1.33, 11.78), -92.0),
        ("Door_Outer_R", at(1.62, 1.42, 9.70), at(1.62, 1.42, 11.78), 95.0),
    ]
    made.opening(pod, MAIN_DOORS, FROM_ABOVE, down, (0.0, 0.56, 0.0), leaves, "gear")
    fixed.triangles += tank.triangles + tank.mirrored().triangles + boom.triangles + boom.mirrored().triangles + pod.triangles + pod.mirrored().triangles

    # --- Nozzles
    middle = lambda s: ((pod_in(POD_END) + pod_out(POD_END)) / 2, 1.945, s - ORIGIN_S)
    circle = lambda s, r: [
        add(middle(s), (-r * math.cos(2 * math.pi * i / around), r * math.sin(2 * math.pi * i / around), 0.0)) for i in range(around)
    ]
    nozzle = Shape()
    nozzle.rings([pod_section(POD_END, around), circle(POD_END + 0.03, 0.505)], "metal", closed=True)
    nozzle.rings([circle(s, r) for s, r in ((17.33, 0.505), (17.6, 0.50), (17.85, 0.46), (18.08, 0.40))], "nozzle", closed=True)
    inside = Shape()
    inside.rings([circle(s, r) for s, r in ((18.08, 0.40), (18.08, 0.38), (17.7, 0.38), (16.9, 0.48), (16.0, 0.46))][1:], "hot", closed=True)
    nozzle.rings([circle(18.08, 0.40), circle(18.082, 0.38)], "nozzle", closed=True)
    nozzle += inside
    nozzle.fan(circle(16.0, 0.46)[::-1], "dark")
    nozzle += af.flame_holder(middle(16.25), 0.44, around)
    fixed.triangles += nozzle.triangles + nozzle.mirrored().triangles

    # --- Wings and tails
    wing = Wing(WING_LE, WING_TE, line([(1.5, 0.056), (6.52, 0.030)]), lambda h, s, up: at(h, wing_y(h) + up, s), detail)
    flat = wing.panel(1.5, FLAP_FROM)
    flat += wing.panel(FLAP_FROM, AILERON_FROM, None, FLAP_LINE)
    flat += wing.panel(AILERON_FROM, AILERON_TO, None, AILERON_LINE)
    flat += wing.panel(AILERON_TO, WING_TIP)
    fixed.triangles += flat.triangles + flat.mirrored().triangles
    gap = 0.001
    ahead = lambda points, by: [(h, s + by) for h, s in points]
    movers = {
        "Flap": wing.panel(FLAP_FROM + gap, AILERON_FROM - gap, ahead(FLAP_LINE, gap), None),
        "Aileron": wing.panel(AILERON_FROM + gap, AILERON_TO - gap, ahead(AILERON_LINE, gap), None),
    }
    stab = Wing(STAB_LE, STAB_TE, 0.045, lambda h, s, up: at(h, 2.10 + up, s), detail)
    movers["Stabilator"] = stab.panel(1.84, 4.31)
    fin_up = unit((FIN_TIP[0] - FIN_ROOT[0], FIN_TIP[1] - FIN_ROOT[1], 0.0))
    fin_out = (fin_up[1], -fin_up[0], 0.0)
    on_fin = lambda h, s, up: add(add(at(FIN_ROOT[0], FIN_ROOT[1], s), fin_up, h), fin_out, up)
    fin = Wing([(-0.2, 15.74)] + FIN_LE, [(-0.2, 18.90)] + FIN_TE, 0.045, on_fin, detail)
    upright = fin.panel(-0.2, RUDDER_FROM)
    upright += fin.panel(RUDDER_FROM, RUDDER_TO, None, RUDDER_LINE)
    upright += fin.panel(RUDDER_TO, FIN_HEIGHT)
    fixed.triangles += upright.triangles + upright.mirrored().triangles
    movers["Rudder"] = fin.panel(RUDDER_FROM + gap, RUDDER_TO - gap, ahead(RUDDER_LINE, gap), None)

    sides = {0: 12, 1: 8, 2: 5}[detail]
    tip_y = wing_y(WING_TIP)
    for side, paint in ((1, "green"), (-1, "red")):
        light = box(at(6.49, tip_y - 0.02, 14.30), at(6.535, tip_y + 0.02, 14.52), paint)
        fixed.triangles += (light if side > 0 else light.mirrored()).triangles
    # Pods on the fin tips: the left one is larger, for a warning receiver and a jammer.
    for side, radius, start in ((-1, 0.085, 17.90), (1, 0.055, 18.05)):
        x = side * FIN_TIP[0]
        pod = rod(at(x, FIN_TIP[1] + 0.01, start), at(x, FIN_TIP[1] + 0.01, 19.02), radius, "skin", sides, radius * 0.85)
        pod += rod(at(x, FIN_TIP[1] + 0.01, start), at(x, FIN_TIP[1] + 0.01, start - 0.16), radius, "skin", sides, 0.01)
        fixed.triangles += pod.triangles

    # The wing pylon, which stays on, with an arm on each side for the launch rails of missiles.
    pylon = Shape()
    rows = []
    for y, front, back in ((2.36, 10.72, 13.25), (1.80, 11.15, 12.85)):
        blade = ((0.0, 0.0), (0.12, 0.7), (0.35, 1.0), (0.7, 0.8), (1.0, 0.05), (0.7, -0.8), (0.35, -1.0), (0.12, -0.7))
        rows.append([at(PYLON_W + 0.06 * b, y, front + (back - front) * a) for a, b in blade])
    pylon.rings(rows[::-1], "skin", closed=True)
    pylon.fan(rows[1], "skin")
    pylon += box(at(PYLON_W - 0.32, 2.05, 11.40), at(PYLON_W + 0.32, 2.11, 12.30), "skin")
    fixed.triangles += pylon.triangles + pylon.mirrored().triangles

    # Between the nozzles.
    tail = Shape()
    rows = []
    for s, w, low, high in ((15.6, 0.14, 1.60, 2.62), (17.0, 0.13, 1.70, 2.48), (17.7, 0.09, 1.85, 2.28), (18.05, 0.03, 1.98, 2.12)):
        rows.append([at(0.0, high, s), at(w, high - 0.03, s), at(w, low + 0.03, s), at(0.0, low, s)])
    tail.rings(rows, "skin")
    tail.fan(rows[-1][::-1], "skin")
    fixed.triangles += tail.triangles + tail.mirrored().triangles

    # --- Speed brake on the back, hinged in front and pushed up by a strut; arresting hook between the engines
    top = body_top(BRAKE[0][1])
    made.opening(fore, [BRAKE], FROM_ABOVE, (0.0, 1.0, 0.0), (0.0, -0.12, 0.0), [("Speed_Brake", at(-0.4, top, BRAKE[0][1]), at(0.4, top, BRAKE[0][1]), -45.0)], "brake")
    shape, *rest = made.others["Speed_Brake"]
    shape += rod(at(0.0, body_top(BRAKE[0][1] + 0.9) - 0.02, BRAKE[0][1] + 0.9), at(0.0, top - 0.98, BRAKE[0][1] + 0.82), 0.045, "metal", sides)
    made.others["Speed_Brake"] = (shape, *rest)
    made.others["Hook"] = af.arresting_hook(at(0.0, 1.48, 14.75), at(0.0, 1.66, 17.30), sides)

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
    longer = lambda s: 5.4 + (s - 5.4) * 1.08
    wide = [at(w * 1.10, min(skin_y(w, s) - 0.25, 2.50), longer(s)) for w, s in hole]
    lower = [at(w * 1.10, 2.20, longer(s)) for w, s in hole]
    tub.rings([upper, wide, lower], "dark", closed=True)
    tub.fan(lower[::-1], "dark")
    fixed.triangles += tub.triangles + tub.reversed().triangles
    glass_top = curve([(3.17, 2.822), (3.58, 3.06), (4.17, 3.34), (4.75, 3.55), (5.34, 3.68), (6.0, 3.71), (6.5, 3.69), (7.1, 3.57), (7.7, 3.39), (8.15, 3.25)])
    # The frame of the glass reaches further back than the opening, over the hump of the spine.
    half_w = curve(sorted((s, w) for w, s in canopy_outline(2) if w >= 0 and s < 6.9) + [(7.5, 0.40), (8.15, 0.28)])
    near = sorted((s, w) for w, s in hole if w >= 0 and s < 4.0)
    half_w = lambda s, far=half_w, close=line(near): close(s) if s < near[-1][0] else far(s)
    rows, bows = [], []
    n = count(14, 6)
    for s in af.with_breaks([s for s, _ in near] + spread(near[-1][0], 8.15, count(22, 8))[1:], [4.38, 6.02]):
        w = max(half_w(s), 0.004)
        base = skin_y(w, s)
        top = max(glass_top(s), base + 0.002)
        row = []
        for i in range(n + 1):
            angle = math.pi * i / n
            x = -math.cos(angle)
            row.append(at(w * math.copysign(abs(x) ** 0.92, x), base + (top - base) * math.sin(angle) ** 0.85, s))
        rows.append((s, row))
        if s in (4.38, 6.02):
            bows.append([at(w * math.copysign(abs(math.cos(a)) ** 0.92, -math.cos(a)), base + (top - base) * math.sin(a) ** 0.85, s) for a in spread(0.0, math.pi, count(30, 6))])
    # The windshield in front of the bow stays, the rest opens.
    windshield = [row for s, row in rows if s <= 4.38]
    opens = [row for s, row in rows if s >= 4.38]
    fixed.rings(windshield, "glass")
    glass = Shape()
    glass.rings(opens, "glass")
    glass.fan(opens[-1], "frame")
    glass.fan(opens[-1][::-1], "frame")
    if detail < 2:
        sides_of = 6 if detail == 0 else 4
        left, right = ([row[i] for row in windshield] for i in (0, -1))
        fixed += af.tube(left[::-1] + right[1:], 0.022, "frame", sides_of)
        fixed += af.tube(bows[0], 0.022, "frame", sides_of, across=(0.0, 0.0, 1.0))
        for i in (0, -1):
            glass += af.tube([row[i] for row in opens], 0.022, "frame", sides_of, across=(0.0, 1.0, 0.0))
        for bow in [*bows, rows[-1][1]]:
            glass += af.tube(bow, 0.022, "frame", sides_of, across=(0.0, 0.0, 1.0))
    made.parts["Canopy"] = glass
    if detail < 2:
        # The seat of the weapon systems officer, and the top of the panel in front of it.
        fixed += box(at(-0.24, 2.30, 6.98), at(0.24, 3.12, 7.14), "frame")
        fixed += box(at(-0.15, 3.12, 6.98), at(0.15, 3.32, 7.12), "tyre")
        fixed += box(at(-0.24, 2.30, 6.52), at(0.24, 2.42, 6.98), "frame")
        fixed += box(at(-0.36, 2.30, 5.98), at(0.36, 2.86, 6.12), "tyre")

    # --- Landing gear
    # Nose: forward into its bay, straight up.
    pivot = at(0.0, 1.76, 6.08)
    axle = at(0.0, 0.28, 6.15)
    leg = rod(pivot, mix(pivot, axle, 0.60), 0.070, "white", sides)
    leg += rod(mix(pivot, axle, 0.55), add(axle, (0.0, 0.36, 0.0)), 0.045, "metal", sides)
    turning = af.wheel(axle, (1.0, 0.0, 0.0), 0.28, 0.17, detail)
    for x in (-0.12, 0.12):  # The fork turns with the wheel.
        turning += rod(add(axle, (x, 0.0, 0.0)), add(axle, (x * 0.4, 0.38, 0.0)), 0.026, "white", sides)
    turning += rod(add(axle, (-0.13, 0, 0)), add(axle, (0.13, 0, 0)), 0.03, "metal", sides)
    if detail < 2:
        leg += rod(mix(pivot, axle, 0.50), add(pivot, (0, -0.06, -0.22)), 0.035, "white", sides)
        leg += rod(add(mix(pivot, axle, 0.42), (0, 0, -0.06)), add(mix(pivot, axle, 0.42), (0, 0, -0.15)), 0.07, "metal", sides)
    made.parts["Gear_Nose"] = leg
    made.parts["Wheel_Nose"] = turning
    made.gear.append(("Gear_Nose", pivot, turn_about((1, 0, 0), math.radians(97.0))))
    made.gear.append(("Wheel_Nose", axle, (0, 0, 0, 1)))
    # Main: a straight leg that swings forward while the wheel turns flat.
    pivot = at(1.12, 1.60, 11.52)
    knee = at(1.16, 0.95, 11.55)
    axle = at(1.375, 0.457, 11.57)
    end = add(axle, (-0.19, 0.0, 0.0))
    leg = rod(pivot, knee, 0.085, "white", sides, 0.07)
    leg += rod(knee, end, 0.062, "white", sides)
    leg += rod(end, add(axle, (0.08, 0, 0)), 0.045, "metal", sides)
    if detail < 2:
        leg += rod(mix(pivot, end, 0.62), add(pivot, (-0.02, -0.06, -0.55)), 0.036, "metal", sides)
        leg += rod(mix(pivot, knee, 0.55), add(pivot, (-0.32, -0.02, 0.0)), 0.035, "white", sides)
    made.parts["Gear_Main_R"] = leg
    made.parts["Wheel_Main_R"] = af.wheel(axle, (1.0, 0.0, 0.0), 0.457, 0.28, detail)
    stowed = at(1.165, 1.58, 10.36)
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
        # Degrees for elevator, aileron, rudder, trailing and leading flaps at full travel.
        made.describe(
            {
                "Flap": (at(FLAP_FROM, wing_y(FLAP_FROM), 14.54), at(AILERON_FROM, wing_y(AILERON_FROM), 14.54), (0, 0, 0, 1, 0)),
                "Aileron": (at(AILERON_FROM, wing_y(AILERON_FROM), 14.54), at(AILERON_TO, wing_y(AILERON_TO), 15.12), (0, 20, 0, 0, 0)),
                "Stabilator": (at(1.8, 2.10, 17.75), at(4.2, 2.10, 17.75), (-25, 8, 0, 0, 0)),
                "Rudder": (low, high, (0, 0, 30, 0, 0)),
            }
        )
    return model


if __name__ == "__main__":
    af.main(sys.argv, __doc__, "f15e", build)
