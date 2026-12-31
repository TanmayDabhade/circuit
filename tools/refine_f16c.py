#!/usr/bin/env python3
"""Rebuilds the mechanical parts of an F-16C model: gear bays, doors, landing gear, tail, speedbrakes and pylons.

usage: python3 tools/refine_f16c.py INPUT.glb DETAIL OUTPUT.glb

DETAIL is 0, 1 or 2, the level of detail. INPUT comes from tools/open_f16c_cockpit.py (0) or tools/make_f16c_level.py.

In the original the gear bays are black plates in front of a closed skin, the doors do not cover them, the legs turn about
points outside the skin and so cannot disappear, and tail and pylons are boards with square edges. Here
- the bays are cut out of the skin. What is cut out becomes the door, so that a closed door is the skin itself;
- the legs are built anew around points inside. The main gear swings forward; the nose gear swings back and its wheel turns
  flat. Turns and pivots are printed for aircraft.cfg. The program stops if a stowed leg or wheel would touch the skin;
- stabilators, fin, rudder, ventral fins and pylons get a section like a lens, the speedbrakes a sharp rear edge.
Pictures and all other parts stay as they are.

Axes: nose -X, up +Y, left wing +Z, metres. Needs nothing beyond Python 3.
"""

import math
import struct
import sys

from make_f16c_level import Model, drop_unused_accessors, primitives

SKIN = "Airframe"
COWL = "Fuel tanks and stores"
ENAMEL = "Landing gear enamel"
CHROME = "Hydraulic chrome"
RUBBER = "Rubber and nonreflective trim"
DARK = "Dark mechanical metal"
FLYING = "Flying surfaces"
SIDES = {0: 14, 1: 8, 2: 5}  # Of a round rod.
CHORD_STEPS = {0: 12, 1: 6, 2: 4}


# --- Vectors, turns -------------------------------------------------------------------------------------------------


def add(a, b, scale=1.0):
    return tuple(x + scale * y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    size = math.sqrt(dot(a, a))
    return tuple(x / size for x in a) if size > 1e-12 else (0.0, 1.0, 0.0)


def mix(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def mirrored(a):
    return (a[0], a[1], -a[2])


def turn_between(a1, a2, b1, b2):
    """The rotation, as three rows, that takes direction a1 to b1 and the part of a2 across it to that of b2."""

    def frame(x, y):
        x = unit(x)
        z = unit(cross(x, y))
        return x, cross(z, x), z

    a, b = frame(a1, a2), frame(b1, b2)
    return tuple(tuple(sum(b[k][i] * a[k][j] for k in range(3)) for j in range(3)) for i in range(3))


def turned(matrix, a):
    return tuple(dot(row, a) for row in matrix)


def back(matrix):
    return tuple(zip(*matrix))


def times(a, b):
    return tuple(tuple(dot(row, column) for column in zip(*b)) for row in a)


def about(matrix, pivot, point):
    return add(pivot, turned(matrix, sub(point, pivot)))


def quaternion(m):
    """x y z w, w not negative. Good for any rotation of less than half a turn by a safe margin."""
    w = math.sqrt(max(0.0, 1 + m[0][0] + m[1][1] + m[2][2])) / 2
    if w < 0.05:
        sys.exit("error: a part would turn by half a turn, which has no direction")
    return ((m[2][1] - m[1][2]) / (4 * w), (m[0][2] - m[2][0]) / (4 * w), (m[1][0] - m[0][1]) / (4 * w), w)


# --- Meshes ---------------------------------------------------------------------------------------------------------


class Shape:
    """Triangles with their own corners: position, normal, picture place, joint."""

    def __init__(self):
        self.corners = []
        self.triangles = []

    def corner(self, point, normal, uv=(0.0, 0.0), joint=None):
        self.corners.append((tuple(point), unit(normal), tuple(uv), joint))
        return len(self.corners) - 1

    def flat(self, points, uvs=None, away_from=None, joint=None):
        """A flat polygon. Its front looks away from a point, or follows the order of its corners."""
        normal = unit(cross(sub(points[1], points[0]), sub(points[2], points[0])))
        order = list(range(len(points)))
        if away_from is not None and dot(normal, sub(points[0], away_from)) < 0:
            normal = tuple(-x for x in normal)
            order.reverse()
        at = [self.corner(points[i], normal, uvs[i] if uvs else (0.0, 0.0), joint) for i in order]
        self.triangles += [(at[0], at[i], at[i + 1]) for i in range(1, len(at) - 1)]

    def rod(self, a, b, radius, sides, radius_b=None, joint=None):
        """A round rod with flat ends."""
        radius_b = radius if radius_b is None else radius_b
        axis = unit(sub(b, a))
        u = unit(cross(axis, (0.0, 1.0, 0.0) if abs(axis[1]) < 0.9 else (1.0, 0.0, 0.0)))
        v = cross(axis, u)
        around = [
            add(tuple(math.cos(t) * x for x in u), v, math.sin(t)) for t in (2 * math.pi * i / sides for i in range(sides))
        ]
        first = [(self.corner(add(a, d, radius), d, joint=joint), self.corner(add(b, d, radius_b), d, joint=joint)) for d in around]
        for i in range(sides):
            (a0, b0), (a1, b1) = first[i], first[(i + 1) % sides]
            self.triangles += [(a0, a1, b1), (a0, b1, b0)]
        self.flat([add(a, d, radius) for d in reversed(around)], joint=joint)
        self.flat([add(b, d, radius_b) for d in around], joint=joint)

    def box(self, center, x, y, z, joint=None):
        """A box from its middle and three half edges."""
        for along, u, v in ((x, y, z), (y, z, x), (z, x, y)):
            for side in (-1, 1):
                middle = add(center, along, side)
                self.flat(
                    [add(add(middle, u, p), v, q) for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1))],
                    away_from=center,
                    joint=joint,
                )

    def mirrored(self, joints=None):
        joints = joints or {}
        other = Shape()
        other.corners = [(mirrored(p), mirrored(n), uv, joints.get(j, j)) for p, n, uv, j in self.corners]
        other.triangles = [(a, c, b) for a, b, c in self.triangles]
        return other

    def moved(self, matrix, pivot):
        other = Shape()
        other.corners = [(about(matrix, pivot, p), turned(matrix, n), uv, j) for p, n, uv, j in self.corners]
        other.triangles = list(self.triangles)
        return other


def read(model, primitive):
    """The primitive as a Shape, without joints."""

    def values(index, letter, count):
        accessor = model.json["accessors"][index]
        view = model.json["bufferViews"][accessor["bufferView"]]
        size = struct.calcsize(f"<{count}{letter}")
        stride = view.get("byteStride", size)
        body, start = model.bodies[accessor["bufferView"]], accessor.get("byteOffset", 0)
        return [struct.unpack_from(f"<{count}{letter}", body, start + i * stride) for i in range(accessor["count"])]

    names = primitive["attributes"]
    shape = Shape()
    positions, normals = values(names["POSITION"], "f", 3), values(names["NORMAL"], "f", 3)
    shape.corners = [(p, n, t, None) for p, n, t in zip(positions, normals, values(names["TEXCOORD_0"], "f", 2))]
    kind = {5121: "B", 5123: "H", 5125: "I"}[model.json["accessors"][primitive["indices"]]["componentType"]]
    flat = [v[0] for v in values(primitive["indices"], kind, 1)]
    shape.triangles = list(zip(flat[::3], flat[1::3], flat[2::3]))
    return shape


def write(model, primitive, shape, part):
    """Puts a shape into the primitive. Corners belong to the joint `part` unless they name another."""
    joints = {model.json["nodes"][node]["name"]: i for i, node in enumerate(model.json["skins"][0]["joints"])}
    used = sorted({i for triangle in shape.triangles for i in triangle})
    place = {old: new for new, old in enumerate(used)}
    corners = [shape.corners[i] for i in used]

    def store(body, component, kind, count, **more):
        model.json["bufferViews"].append({"buffer": 0})
        model.bodies.append(body)
        accessor = {"bufferView": len(model.bodies) - 1, "componentType": component, "count": count, "type": kind, **more}
        model.json["accessors"].append(accessor)
        return len(model.json["accessors"]) - 1

    floats = [struct.pack("<3f", *c[0]) for c in corners]
    exact = [struct.unpack("<3f", b) for b in floats]
    count = len(corners)
    primitive["attributes"] = {
        "POSITION": store(b"".join(floats), 5126, "VEC3", count, min=[min(p[i] for p in exact) for i in range(3)], max=[max(p[i] for p in exact) for i in range(3)]),
        "NORMAL": store(b"".join(struct.pack("<3f", *c[1]) for c in corners), 5126, "VEC3", count),
        "TEXCOORD_0": store(b"".join(struct.pack("<2f", *c[2]) for c in corners), 5126, "VEC2", count),
        "JOINTS_0": store(b"".join(struct.pack("<4B", joints[c[3] or part], 0, 0, 0) for c in corners), 5121, "VEC4", count),
        "WEIGHTS_0": store(struct.pack("<4f", 1, 0, 0, 0) * count, 5126, "VEC4", count),
    }
    indices = [place[i] for triangle in shape.triangles for i in triangle]
    primitive["indices"] = store(struct.pack(f"<{len(indices)}I", *indices), 5125, "SCALAR", len(indices))


def split(shape, limits, highest, any_side=False):
    """Cuts a shape along the edges of a rectangle in x and z. Returns (outside, inside).

    Only triangles below `highest` and, unless `any_side`, with their front down can be inside.
    """
    outside, inside = Shape(), Shape()
    outside.corners = list(shape.corners)

    def cut(polygon, axis, limit, sign):
        """Two halves of a polygon: where sign * (value - limit) is negative, and the rest."""
        halves = [], []
        for i, corner in enumerate(polygon):
            after = polygon[(i + 1) % len(polygon)]
            d, e = (sign * (c[0][axis] - limit) for c in (corner, after))
            halves[d >= 0].append(corner)
            if (d >= 0) != (e >= 0):
                t = d / (d - e)
                p = list(mix(corner[0], after[0], t))
                p[axis] = limit
                between = (tuple(p), unit(mix(corner[1], after[1], t)), mix(corner[2], after[2], t), None)
                halves[0].append(between)
                halves[1].append(between)
        return halves

    def put(target, polygon):
        at = len(target.corners)
        target.corners += polygon
        for i in range(1, len(polygon) - 1):
            p, q, r = (polygon[k][0] for k in (0, i, i + 1))
            if math.hypot(*cross(sub(q, p), sub(r, p))) > 1e-10:
                target.triangles.append((at, at + i, at + i + 1))

    (x0, x1), (z0, z1) = limits
    for triangle in shape.triangles:
        polygon = [shape.corners[i] for i in triangle]
        facing = cross(sub(polygon[1][0], polygon[0][0]), sub(polygon[2][0], polygon[0][0]))
        points = [c[0] for c in polygon]
        beside = (
            max(p[0] for p in points) <= x0 or min(p[0] for p in points) >= x1
            or max(p[2] for p in points) <= z0 or min(p[2] for p in points) >= z1
        )
        if beside or (facing[1] >= 0 and not any_side) or min(p[1] for p in points) > highest:
            outside.triangles.append(triangle)
            continue
        rest = []
        for axis, limit, sign in ((0, x0, -1), (0, x1, 1), (2, z0, -1), (2, z1, 1)):
            polygon, piece = cut(polygon, axis, limit, sign)
            if len(piece) >= 3:
                rest.append(piece)
            if len(polygon) < 3:
                break
        for piece in rest:
            put(outside, piece)
        if len(polygon) >= 3:
            put(inside, polygon)
    return outside, inside


def edge_loop(shape):
    """The points around a piece of skin, in order."""

    def key(point):
        return tuple(round(value, 5) for value in point)

    points, directed = {}, set()
    for triangle in shape.triangles:
        at = [key(shape.corners[i][0]) for i in triangle]
        for i in range(3):
            points[at[i]] = shape.corners[triangle[i]][0]
            if at[i] != at[(i + 1) % 3]:
                directed.add((at[i], at[(i + 1) % 3]))
    after = {a: b for a, b in directed if (b, a) not in directed}
    start = min(after)
    loop, now = [start], after[start]
    while now != start and now in after and len(loop) <= len(after):
        loop.append(now)
        now = after[now]
    if now != start or len(loop) < 0.8 * len(after):
        sys.exit("error: a door does not have one closed edge")
    return [points[p] for p in loop]


# --- Gear bays and doors --------------------------------------------------------------------------------------------


class Bay:
    def __init__(self, limits, highest, roof, material, hinge_side, open_rad):
        self.limits, self.highest, self.roof, self.material = limits, highest, roof, material
        self.hinge_side = hinge_side  # Of the rectangle: its lower (0) or upper (1) z.
        self.open_rad = open_rad  # About +X, from closed to open.


# The opening of the main gear follows the rising side of the fuselage. The nose bay lies between the skin of the air inlet
# and its duct, whose floor is raised to make room.
MAIN_BAY = Bay(((0.26, 2.10), (0.33, 0.86)), 1.56, lambda x: 1.80, SKIN, 1, 0.84)
NOSE_BAY = Bay(((-1.78, -0.32), (-0.26, 0.26)), 1.00, lambda x: 1.19, COWL, 0, 1.50)

# Here the belly of the original fuselage hung into the duct.
INSIDE_DUCT = ((-2.0, -0.69), (-0.5, 0.5))


def open_bay(model, bay, door_part, detail):
    """Cuts the opening and returns (lining, door skin, door inside, closed turn, hinge)."""
    root = primitives(model)
    name = next(key for key in root if key[0] == "F16C_Root" and key[1].startswith(bay.material))
    outside, skin = split(read(model, root[name]), bay.limits, bay.highest)
    if not skin.triangles:
        sys.exit("error: there is no skin where the gear bay should be")
    write(model, root[name], outside, "Root")
    loop = edge_loop(skin)

    lining = Shape()
    middle = tuple(sum(p[i] for p in loop) / len(loop) for i in range(3))
    top = [(p[0], bay.roof(p[0]), p[2]) for p in loop]
    inside = add(middle, (0.0, 1.0, 0.0), 0.25)

    def facing(points):  # Seen from inside the bay.
        normal = cross(sub(points[1], points[0]), sub(points[2], points[0]))
        lining.flat(points if dot(normal, sub(inside, points[0])) > 0 else points[::-1])

    for i, p in enumerate(loop):
        k = (i + 1) % len(loop)
        if math.dist(p, loop[k]) > 1e-4:
            facing([p, loop[k], top[k], top[i]])
    (x0, x1), (z0, z1) = bay.limits
    facing([(x, bay.roof(x), z) for x, z in ((x0, z0), (x1, z0), (x1, z1), (x0, z1))])
    if detail == 0:  # Frames and pipes.
        for i in range(1, 6):
            x = x0 + (x1 - x0) * i / 6
            lining.box((x, bay.roof(x) - 0.012, (z0 + z1) / 2), (0.012, 0, 0), (0, 0.012, 0), (0, 0, (z1 - z0) / 2))
        for z in (0.25, 0.32, 0.75):
            z = z0 + (z1 - z0) * z
            lining.rod((x0, bay.roof(x0) - 0.03, z), (x1, bay.roof(x1) - 0.03, z), 0.009, 6)

    # The hinge runs along the skin at one edge of the opening.
    hinge_z = bay.limits[1][bay.hinge_side]
    heights = [p[1] for p in loop if abs(p[2] - hinge_z) < 1e-4]
    hinge = ((x0 + x1) / 2, sum(heights) / len(heights), hinge_z)
    c, s = math.cos(bay.open_rad), math.sin(bay.open_rad)
    opening = ((1, 0, 0), (0, c, -s), (0, s, c))
    if hinge_z > 0:  # Down and outwards.
        opening = back(opening)
    lined = Shape()
    depth = 0.014
    inner = {}
    for triangle in skin.triangles:
        for i in triangle:
            p, n, _, _ = skin.corners[i]
            inner[i] = lined.corner(add(p, n, -depth), tuple(-x for x in n))
        lined.triangles.append(tuple(inner[i] for i in reversed(triangle)))
    for i, p in enumerate(loop):
        q = loop[(i + 1) % len(loop)]
        if math.dist(p, q) > 1e-4:
            up = (0.0, depth, -0.5 * depth if hinge_z > 0 else 0.0)
            lined.flat([p, q, add(q, up), add(p, up)], away_from=add(middle, up, 0.5))
    # Doors hang open in the file, because it shows the gear down.
    return lining, skin.moved(opening, hinge), lined.moved(opening, hinge), quaternion(back(opening)), hinge


# --- Landing gear ---------------------------------------------------------------------------------------------------

# Left side. The leg turns about a point inside the bay; the wheel is the one of the original.
MAIN_PIVOT = (1.88, 1.42, 0.50)
MAIN_WHEEL = (1.72, 0.34, 1.15)
MAIN_AXLE_Z = 0.97  # Where the leg meets the axle.
MAIN_STOWED = (0.0, 0.03, 0.0)  # Direction to the wheel, before adding the way forward.
# Across the skin over the bay, outwards.
MAIN_SKIN_NORMAL = (0.0, -0.72, 0.69)

NOSE_PIVOT = (-1.55, 1.13, 0.0)
NOSE_WHEEL = (-1.895, 0.235, 0.0)


def main_gear(detail):
    sides = SIDES[detail]
    leg, chrome, dark = Shape(), Shape(), Shape()
    axle = (MAIN_WHEEL[0], MAIN_WHEEL[1], MAIN_AXLE_Z)
    knee = mix(MAIN_PIVOT, axle, 0.60)
    leg.rod(add(MAIN_PIVOT, (0.13, 0, 0), -1), add(MAIN_PIVOT, (0.13, 0, 0)), 0.045, sides)
    leg.rod(MAIN_PIVOT, knee, 0.058, sides, 0.050)
    leg.rod(mix(MAIN_PIVOT, axle, 0.56), mix(MAIN_PIVOT, axle, 0.62), 0.062, sides)
    chrome.rod(knee, axle, 0.036, sides)
    leg.rod(add(axle, (0, 0, 0.05), -1), (axle[0], axle[1], 1.06), 0.055, sides)
    # The brace runs forward and up to its own hinge.
    brace = add(MAIN_PIVOT, (-0.36, 0.05, -0.06))
    leg.rod(brace, mix(MAIN_PIVOT, axle, 0.52), 0.030, sides, 0.026)
    leg.rod(add(brace, (0.05, 0, 0), -1), add(brace, (0.05, 0, 0)), 0.036, sides)
    if detail < 2:
        aft = (0.085, 0.02, 0.0)
        scissors = [mix(MAIN_PIVOT, axle, 0.61), add(mix(MAIN_PIVOT, axle, 0.80), aft), mix(MAIN_PIVOT, axle, 0.97)]
        leg.rod(scissors[0], scissors[1], 0.017, max(4, sides // 2))
        leg.rod(scissors[1], scissors[2], 0.017, max(4, sides // 2))
        for offset in ((0.062, 0.0, 0.012), (0.055, 0.0, -0.03)):
            points = [add(mix(MAIN_PIVOT, axle, t), offset) for t in (0.08, 0.35, 0.58)] + [add(axle, (0.0, 0.055, 0.02))]
            for p, q in zip(points, points[1:]):
                dark.rod(p, q, 0.008, max(4, sides // 3))
    return {ENAMEL: leg, CHROME: chrome, DARK: dark}


def nose_gear(detail):
    """The arm that holds the wheel turns with it, about the axis of the leg."""
    sides = SIDES[detail]
    leg, chrome, dark = Shape(), Shape(), Shape()
    along = sub(NOSE_WHEEL, NOSE_PIVOT)
    leg.rod(add(NOSE_PIVOT, (0, 0, 0.14), -1), add(NOSE_PIVOT, (0, 0, 0.14)), 0.036, sides)
    leg.rod(NOSE_PIVOT, add(NOSE_PIVOT, along, 0.48), 0.046, sides, 0.042)
    chrome.rod(add(NOSE_PIVOT, along, 0.48), add(NOSE_PIVOT, along, 0.68), 0.030, sides)
    for z in (-0.11, 0.11):  # The brace starts at both sides of the bay, next to the hinge of the leg.
        leg.rod((-1.40, 1.12, z), add(NOSE_PIVOT, along, 0.40), 0.018, max(4, sides // 2))
    turning = "Wheel_Nose"
    crown = add(NOSE_PIVOT, along, 0.70)
    leg.rod(add(crown, along, -0.03), add(crown, along, 0.03), 0.048, sides, joint=turning)
    for z in (0.112,):  # One arm, on the side that is on top when the gear is up.
        end = (NOSE_WHEEL[0], NOSE_WHEEL[1], z)
        top = add(crown, (0, 0, z))
        middle = mix(top, end, 0.5)
        half = tuple(0.5 * x for x in sub(end, top))
        leg.box(middle, half, tuple(0.030 * x for x in unit(cross(half, (0, 0, 1)))), (0, 0, 0.012), joint=turning)
        leg.rod((end[0], end[1], z - 0.02), (end[0], end[1], z + 0.016), 0.038, sides, joint=turning)
    leg.box(add(crown, (0, 0, 0.056)), (0, 0, 0.068), tuple(0.030 * x for x in unit(along)), tuple(0.030 * x for x in unit(cross(along, (0, 0, 1)))), joint=turning)
    if detail < 2:
        # Two lamps on the leg, taxi and landing.
        for z in (-0.075, 0.075):
            lamp = add(add(NOSE_PIVOT, along, 0.36), (-0.03, 0, z))
            dark.rod(lamp, add(lamp, (-0.055, 0.0, 0.0)), 0.034, sides, 0.044)
            chrome.rod(add(lamp, (-0.0555, 0, 0)), add(lamp, (-0.058, 0, 0)), 0.040, sides)
        dark.rod(add(NOSE_PIVOT, (0.05, -0.02, 0.02)), add(add(NOSE_PIVOT, along, 0.66), (0.045, 0, 0.02)), 0.007, 4)
    return {ENAMEL: leg, CHROME: chrome, DARK: dark}


def stowed_main():
    """Turns of leg and wheel, the latter within the leg's own axes."""
    arm = sub(MAIN_WHEEL, MAIN_PIVOT)
    length = math.hypot(*arm)
    ahead = unit((-length, 0.02, 0.0))
    # The leg rolls so that its brace, which points forward when down, points up and in when stowed.
    leg = turn_between(arm, (-1.0, 0.0, 0.0), ahead, (0.0, 0.75, -0.66))
    wheel = turn_between((0, 0, 1), (1, 0, 0), MAIN_SKIN_NORMAL, (1, 0, 0))
    return leg, times(back(leg), wheel)


def stowed_nose():
    arm = sub(NOSE_WHEEL, NOSE_PIVOT)
    aft = unit((1.0, -0.096, 0.0))
    leg = turn_between(arm, (0, 0, 1), aft, (0, 0, 1))
    axis = unit(arm)
    quarter = turn_between(axis, (0, 0, 1), axis, cross((0, 0, 1), axis))
    return leg, quarter


# --- Lenses ---------------------------------------------------------------------------------------------------------


def lens(sections, first, last, steps, close=(True, True)):
    """A thin body between sections (leading point, trailing point, half thickness vector, uv of both on both sides).

    `first` and `last` say which part of the chord to build, so that a rudder continues its fin.
    """
    shape = Shape()

    def thickness(c):
        return 4 * c * (1 - c)  # Two arcs: greatest in the middle, sharp at both ends.

    for side in (0, 1):
        sign = 1 if side == 0 else -1
        grid = []
        for lead, trail, half, uvs in sections:
            row = []
            for i in range(steps + 1):
                c = first + (last - first) * i / steps
                row.append((add(mix(lead, trail, c), half, sign * thickness(c)), mix(uvs[side][0], uvs[side][1], (c - first) / (last - first))))
            grid.append(row)
        for k, row in enumerate(grid):
            below, above = grid[max(k - 1, 0)], grid[min(k + 1, len(grid) - 1)]
            for i, (p, uv) in enumerate(row):
                chordwise = sub(row[min(i + 1, steps)][0], row[max(i - 1, 0)][0])
                normal = unit(cross(chordwise, sub(above[i][0], below[i][0])))
                if dot(normal, sections[k][2]) * sign < 0:
                    normal = tuple(-x for x in normal)
                shape.corner(p, normal, uv)
        at = side * len(grid) * (steps + 1)
        for k in range(len(grid) - 1):
            for i in range(steps):
                a = at + k * (steps + 1) + i
                for t in ((a, a + 1, a + steps + 2), (a, a + steps + 2, a + steps + 1)):
                    p, q, r = (shape.corners[j][0] for j in t)
                    facing = cross(sub(q, p), sub(r, p))
                    if math.hypot(*facing) > 1e-9:
                        front = dot(facing, sections[k][2]) * sign > 0
                        shape.triangles.append(t if front else (t[0], t[2], t[1]))
    # Ends, and the open edges of a part of the chord.
    count = steps + 1
    total = len(sections) * count

    def strip(pairs, away):
        for (a, b), (c, d) in zip(pairs, pairs[1:]):
            points = [shape.corners[i] for i in (a, c, d, b)]
            if max(math.dist(points[0][0], points[3][0]), math.dist(points[1][0], points[2][0])) > 1e-5:
                keep = [p for i, p in enumerate(points) if math.dist(p[0], points[i - 1][0]) > 1e-6]
                if len(keep) >= 3:
                    shape.flat([p[0] for p in keep], [p[2] for p in keep], away_from=away)

    centre = tuple(sum(s[0][i] + s[1][i] for s in sections) / (2 * len(sections)) for i in range(3))
    for k, wanted in ((0, close[0]), (len(sections) - 1, close[1])):
        if wanted:
            strip([(k * count + i, total + k * count + i) for i in range(count)], centre)
    for i, c in ((0, first), (steps, last)):
        if 0 < c < 1:
            strip([(k * count + i, total + k * count + i) for k in range(len(sections))], centre)
    return shape


def picture_of(shape, axis, sign, u_axis, v_axis):
    """How the picture lies on one side of a board: a function from a point to a place in the picture."""
    seen = [c for i in {i for t in shape.triangles for i in t} for c in [shape.corners[i]] if sign * c[1][axis] > 0.9]
    rows = [(c[0][u_axis], c[0][v_axis], 1.0) for c in seen]

    def fit(values):
        m = [[sum(r[i] * r[j] for r in rows) for j in range(3)] + [sum(r[i] * v for r, v in zip(rows, values))] for i in range(3)]
        for i in range(3):
            best = max(range(i, 3), key=lambda k: abs(m[k][i]))
            m[i], m[best] = m[best], m[i]
            m[i] = [x / m[i][i] for x in m[i]]
            for k in range(3):
                if k != i:
                    m[k] = [x - m[k][i] * y for x, y in zip(m[k], m[i])]
        return [row[3] for row in m]

    u, v = fit([c[2][0] for c in seen]), fit([c[2][1] for c in seen])
    return lambda p: tuple(f[0] * p[u_axis] + f[1] * p[v_axis] + f[2] for f in (u, v))


def stabilator(board, steps):
    """Biconvex, 6 % thick at the root and 3.5 % at the tip, as published for the F-16."""
    z = 1 if max(c[0][2] for c in board.corners) > 0 else -1
    pictures = [picture_of(board, 1, side, 0, 2) for side in (1, -1)]

    def section(lead, trail, relative):
        half = (0.0, relative * (trail[0] - lead[0]) / 2, 0.0)
        return lead, trail, half, [(f(lead), f(trail)) for f in pictures]

    # The outline of the original board.
    return lens(
        [
            section((4.449, 1.760, z * 0.829), (7.079, 1.760, z * 0.800), 0.060),
            section((5.806, 1.733, z * 2.779), (7.179, 1.733, z * 2.779), 0.038),
            section((5.960, 1.730, z * 3.000), (6.980, 1.730, z * 3.000), 0.035),
        ],
        0.0,
        1.0,
        steps,
    )


def board_to_lens(board, steps, along, thickness_axis):
    """A box of twelve triangles to a lens with the same outline and greatest thickness. `along` is the span axis."""
    faces = {}
    for a, b, c in board.triangles:
        normal = unit(cross(sub(board.corners[b][0], board.corners[a][0]), sub(board.corners[c][0], board.corners[a][0])))
        side = next((s for s in (1, -1) if s * dot(normal, thickness_axis) > 0.9), 0)
        if side:
            faces.setdefault(side, {}).update({board.corners[i][0]: board.corners[i][2] for i in (a, b, c)})

    def ordered(side):
        corners = sorted(faces[side].items(), key=lambda c: c[0][along])
        return sorted(corners[:2], key=lambda c: c[0][0]) + sorted(corners[2:], key=lambda c: c[0][0])

    front, rear = ordered(1), ordered(-1)
    sections = []
    for i in (0, 2):
        lead, trail = (mix(front[i + k][0], rear[i + k][0], 0.5) for k in (0, 1))
        half = tuple(x / 2 for x in sub(front[i][0], rear[i][0]))
        sections.append((lead, trail, half, [(front[i][1], front[i + 1][1]), (rear[i][1], rear[i + 1][1])]))
    return lens(sections, 0.0, 1.0, steps)


def pieces(shape):
    """Parts of a shape that do not touch each other."""
    parent = {}

    def root(p):
        parent.setdefault(p, p)
        while parent[p] != p:
            parent[p] = parent[parent[p]]
            p = parent[p]
        return p

    def key(i):
        return tuple(round(v, 4) for v in shape.corners[i][0])

    for a, b, c in shape.triangles:
        parent[root(key(b))] = root(key(a))
        parent[root(key(c))] = root(key(a))
    found = {}
    for triangle in shape.triangles:
        found.setdefault(root(key(triangle[0])), []).append(triangle)
    result = []
    for triangles in found.values():
        piece = Shape()
        piece.corners, piece.triangles = shape.corners, triangles
        result.append(piece)
    return result


def extent(shape):
    points = [shape.corners[i][0] for t in shape.triangles for i in t]
    return [(min(p[i] for p in points), max(p[i] for p in points)) for i in range(3)]


def joined(shapes):
    result = Shape()
    for shape in shapes:
        at = len(result.corners)
        result.corners += shape.corners
        result.triangles += [(a + at, b + at, c + at) for a, b, c in shape.triangles]
    return result


# --- The whole model ------------------------------------------------------------------------------------------------


def raise_duct(shape):
    """Lifts the floor of the air duct over the nose bay. Its ceiling stays."""
    result = Shape()
    for piece in pieces(shape):
        (x0, x1), (y0, y1), (z0, z1) = extent(piece)
        if not (-2.9 < x0 and x1 < -0.6 and z1 - z0 > 0.9 and y1 - y0 > 0.5):
            result = joined([result, piece])
            continue
        for limit in (-2.5, -2.2, -1.9, -1.3):
            piece = joined(split(piece, ((limit, 9.0), (-9.0, 9.0)), 9.0, any_side=True))
        corners = []
        for p, n, uv, joint in piece.corners:
            share = min(1.0, max(0.0, (p[0] + 2.81) / 2.11))
            top, floor = 1.49 + 0.15 * share, 0.915 + 0.105 * share
            rise = min(1.0, max(0.0, (p[0] + 2.63) / 0.73))
            raised = floor + (NOSE_BAY.roof(p[0]) + 0.02 - floor) * rise
            corners.append(((p[0], top - (top - p[1]) * (top - raised) / (top - floor), p[2]), n, uv, joint))
        piece.corners = corners
        result = joined([result, piece])
    return result


def main():
    if len(sys.argv) != 4 or sys.argv[2] not in ("0", "1", "2"):
        sys.exit(__doc__)
    model, detail = Model(sys.argv[1]), int(sys.argv[2])
    materials = [m["name"] for m in model.json["materials"]]
    steps = CHORD_STEPS[detail]

    def material(name):
        return next(i for i, m in enumerate(materials) if m.startswith(name))

    def replace(part, shapes):
        """All that a part shows, by material."""
        node = next(n for n in model.json["nodes"] if "mesh" in n and n["name"].partition("_LOD")[0] == "F16C_" + part)
        made = []
        for name, shape in shapes.items():
            if shape.triangles:
                primitive = {"material": material(name)}
                write(model, primitive, shape, part)
                made.append(primitive)
        model.json["meshes"][node["mesh"]]["primitives"] = made

    def change(part, name, function):
        key = next((k for k in primitives(model) if k[0] == "F16C_" + part and k[1].startswith(name)), None)
        if key is None:
            sys.exit(f"error: {part} has no {name}")
        primitive = primitives(model)[key]
        write(model, primitive, function(read(model, primitive)), part)

    # The bays.
    turns, linings = [], []
    for side, sign in (("L", 1), ("R", -1)):
        bay = MAIN_BAY
        if sign < 0:
            z0, z1 = MAIN_BAY.limits[1]
            bay = Bay((MAIN_BAY.limits[0], (-z1, -z0)), MAIN_BAY.highest, MAIN_BAY.roof, SKIN, 0, MAIN_BAY.open_rad)
        lining, skin, inside, closed, hinge = open_bay(model, bay, "Door_Main_" + side, detail)
        linings.append(lining)
        replace("Door_Main_" + side, {SKIN: skin, ENAMEL: inside})
        turns.append(("Door_Main_" + side, hinge, closed))
    lining, skin, inside, closed, hinge = open_bay(model, NOSE_BAY, "Door_Nose", detail)
    linings.append(lining)
    replace("Door_Nose", {COWL: skin, ENAMEL: inside})
    turns.append(("Door_Nose", hinge, closed))

    # Behind the skin of the inlet runs the belly of the fuselage, and above it the duct.
    change("Root", SKIN, lambda shape: split(shape, NOSE_BAY.limits, 1.25)[0])
    change("Root", SKIN, lambda shape: split(shape, INSIDE_DUCT, 1.50)[0])
    change("Root", DARK, raise_duct)
    change("Root", RUBBER, raise_duct)

    # The black plates that stood for the bays.
    def without_plates(shape):
        kept = []
        for piece in pieces(shape):
            (x0, x1), (y0, y1), (z0, z1) = extent(piece)
            plate = y1 - y0 < 0.03 and y1 < 1.1 and (x1 - x0) > 1.0 and z1 - z0 > 0.4
            if not plate:
                kept += piece.triangles
        if len(kept) == len(shape.triangles):
            sys.exit("error: the bays have no black plates; is this file already refined?")
        shape.triangles = kept
        return shape

    change("Root", RUBBER, without_plates)

    # The gear.
    leg, wheel = stowed_main()
    legs = main_gear(detail)
    replace("Gear_Main_L", legs)
    replace("Gear_Main_R", {name: shape.mirrored() for name, shape in legs.items()})
    nose_leg, nose_wheel = stowed_nose()
    nose = nose_gear(detail)
    replace("Gear_Nose", nose)
    for name, pivot, turn in (
        ("Gear_Nose", NOSE_PIVOT, nose_leg), ("Wheel_Nose", NOSE_WHEEL, nose_wheel),
        ("Gear_Main_L", MAIN_PIVOT, leg), ("Wheel_Main_L", MAIN_WHEEL, wheel),
    ):
        x, y, z, w = quaternion(turn)
        turns.append((name, pivot, (x, y, z, w)))
        if name.endswith("_L"):
            turns.append((name[:-1] + "R", mirrored(pivot), (-x, -y, z, w)))

    # Do they fit? Everything that moves must be inside the opening and above the closed door.
    def parts(name):
        return joined([read(model, p) for key, p in primitives(model).items() if key[0] == "F16C_" + name])

    def check(bay, name, wheel_name, shapes, pivot, wheel_pivot, leg_turn, wheel_turn, door):
        closed_turn, door_hinge = door
        x, y, z, w = closed_turn
        s = math.asin(max(-1.0, min(1.0, 2 * (w * x))))
        angle = math.atan2(2 * w * x, 1 - 2 * x * x)
        del s, y, z
        c, s = math.cos(angle), math.sin(angle)
        door_skin = read(model, next(p for key, p in primitives(model).items() if key[0] == "F16C_" + name and key[1].startswith(bay.material)))
        door_skin = door_skin.moved(((1, 0, 0), (0, c, -s), (0, s, c)), door_hinge)
        triangles = [[door_skin.corners[i][0] for i in t] for t in door_skin.triangles]

        def height(px, pz):
            for a, b, d in triangles:
                area = (b[0] - a[0]) * (d[2] - a[2]) - (b[2] - a[2]) * (d[0] - a[0])
                if abs(area) < 1e-12:
                    continue
                u = ((px - a[0]) * (d[2] - a[2]) - (pz - a[2]) * (d[0] - a[0])) / area
                v = ((b[0] - a[0]) * (pz - a[2]) - (b[2] - a[2]) * (px - a[0])) / area
                if u >= -1e-6 and v >= -1e-6 and u + v <= 1 + 1e-6:
                    return a[1] + u * (b[1] - a[1]) + v * (d[1] - a[1])
            return None

        points = set()
        for shape, joint in shapes:
            for p, _, _, own in shape.corners:
                if joint or own:
                    p = about(wheel_turn, wheel_pivot, p)
                points.add(tuple(round(v, 3) for v in about(leg_turn, pivot, p)))
        gap, worst, low, high = 9.0, (), 9.0, -9.0
        for p in points:
            floor = height(p[0], p[2])
            if floor is not None:
                gap, worst = min((gap, worst), (p[1] - floor, p))
            low, high = min(low, p[0]), max(high, p[0])
        (x0, x1), _ = bay.limits
        print(f"{wheel_name}: {1000 * gap:.0f} mm above the closed door, {1000 * (low - x0):.0f} and {1000 * (x1 - high):.0f} mm to the ends")
        if gap < 0.014 or low < x0 or high > x1:
            sys.exit(f"error: the stowed gear does not fit, first at {worst}")

    doors = {name: (closed, hinge) for name, hinge, closed in turns}
    check(MAIN_BAY, "Door_Main_L", "Wheel_Main_L", [(s, False) for s in legs.values()] + [(parts("Wheel_Main_L"), True)], MAIN_PIVOT, MAIN_WHEEL, leg, wheel, doors["Door_Main_L"])
    check(NOSE_BAY, "Door_Nose", "Wheel_Nose", [(s, False) for s in nose.values()] + [(parts("Wheel_Nose"), True)], NOSE_PIVOT, NOSE_WHEEL, nose_leg, nose_wheel, doors["Door_Nose"])

    # The linings are painted like the legs.
    root = next(n for n in model.json["nodes"] if "mesh" in n and n["name"].partition("_LOD")[0] == "F16C_Root")
    primitive = {"material": material(ENAMEL)}
    write(model, primitive, joined(linings), "Root")
    model.json["meshes"][root["mesh"]]["primitives"].append(primitive)

    # Tail.
    for side in "LR":
        change("Stabilator_" + side, FLYING, lambda board: stabilator(board, steps))
    refine_fin(model, steps)

    def sharpen(shape):
        """The rear edge of a speedbrake closes on the other half."""
        points = [c[0] for c in shape.corners]
        ys = [min(p[1] for p in points), max(p[1] for p in points)]
        near = min(ys, key=lambda y: abs(y - 1.80))
        far = max(ys, key=lambda y: abs(y - 1.80))
        corners = []
        for p, n, uv, joint in shape.corners:
            if p[0] > 6.5 and abs(p[1] - far) < 1e-4:
                p = (p[0], near + 0.15 * (far - near), p[2])
            corners.append((p, n, uv, joint))
        shape.corners = corners
        return shape

    for name in ("Airbrake_Upper_L", "Airbrake_Upper_R", "Airbrake_Lower_L", "Airbrake_Lower_R"):
        change(name, FLYING, sharpen)

    # Pylons and ventral fins are boxes among many other things of the same paint.
    def rounder(shape):
        made = []
        for piece in pieces(shape):
            (x0, x1), (y0, y1), _ = extent(piece)
            if len(piece.triangles) == 12 and x1 - x0 > 0.9 and y1 - y0 > 0.3:
                normal = next(
                    unit(cross(sub(piece.corners[b][0], piece.corners[a][0]), sub(piece.corners[c][0], piece.corners[a][0])))
                    for a, b, c in sorted(piece.triangles, key=lambda t: -math.hypot(*cross(sub(piece.corners[t[1]][0], piece.corners[t[0]][0]), sub(piece.corners[t[2]][0], piece.corners[t[0]][0]))))
                )
                piece = board_to_lens(piece, steps, 1, normal)
            made.append(piece)
        return joined(made)

    change("Root", COWL, rounder)

    # The clip that folded the old legs.
    model.json["animations"] = [clip for clip in model.json["animations"] if clip["name"] != "Gear_Retract"]

    # The game hangs its own stores on the pylons (game/store_meshes.cpp). Their joints stay.
    gone = set()
    for node in model.json["nodes"]:
        if node.get("name", "").startswith(("F16C_Store_", "F16C_Targeting_Pod")) and "mesh" in node:
            gone.add(node.pop("mesh"))
            node.pop("skin", None)
    if len(gone) != 10:
        sys.exit(f"error: expected 10 stores, found {len(gone)}")
    kept = [i for i in range(len(model.json["meshes"])) if i not in gone]
    model.json["meshes"] = [model.json["meshes"][i] for i in kept]
    for node in model.json["nodes"]:
        if "mesh" in node:
            node["mesh"] = kept.index(node["mesh"])

    drop_unused_accessors(model)
    model.write(sys.argv[3])
    count = sum(model.json["accessors"][p["indices"]]["count"] // 3 for m in model.json["meshes"] for p in m["primitives"])
    print(f"{count} triangles")
    if detail == 0:
        for name, pivot, turn in turns:
            print(f"gear.{name}.pivot_m = " + " ".join(f"{v:.4g}" for v in pivot))
            print(f"gear.{name}.stowed_xyzw = " + " ".join(f"{v:.6f}" for v in turn))


def refine_fin(model, steps):
    """One section from the leading edge of the fin to the trailing edge of the rudder, divided at the hinge."""
    found = primitives(model)
    names = [("F16C_Root", 1), ("F16C_Root", -1), ("F16C_Rudder", 1), ("F16C_Rudder", -1)]
    boards = {}
    for part, sign in names:
        for key, primitive in found.items():
            if key[0] == part and key[1].startswith("Tail") and key[1].endswith("right") == (sign < 0):
                boards[part, sign] = (primitive, read(model, primitive))

    def hinge_x(y):  # The front edge of the original rudder.
        return 5.79 + (y - 2.47) * (6.91 - 5.79) / (4.79 - 2.47)

    pictures = {sign: picture_of(boards["F16C_Rudder", sign][1], 2, sign, 0, 1) for sign in (1, -1)}
    for part, front in (("F16C_Root", True), ("F16C_Rudder", False)):
        halves = {1: Shape(), -1: Shape()}
        rows = []
        for y in (2.46, 3.05, 3.63, 4.22, 4.80):
            share = (y - 2.46) / 2.34
            lead, trail = 3.87 + share * 2.08, 6.285 + share * 0.989
            relative = 0.053 + share * (0.030 - 0.053)
            gap = 0.006 if front else -0.006
            rows.append((y, lead, trail, relative * (trail - lead) / 2, (hinge_x(y) - gap - lead) / (trail - lead)))
        for sign in (1, -1):
            at = []
            for y, lead, trail, half, hinge in rows:
                first, last = (0.0, hinge) if front else (hinge, 1.0)
                line = []
                for i in range(steps + 1):
                    c = first + (last - first) * i / steps
                    line.append((lead + c * (trail - lead), y, sign * half * 4 * c * (1 - c)))
                at.append(line)
            shape = halves[sign]
            first_corner = len(shape.corners)
            for k, line in enumerate(at):
                below, above = at[max(k - 1, 0)], at[min(k + 1, len(at) - 1)]
                for i, p in enumerate(line):
                    normal = unit(cross(sub(line[min(i + 1, steps)], line[max(i - 1, 0)]), sub(above[i], below[i])))
                    if normal[2] * sign < 0:
                        normal = tuple(-x for x in normal)
                    shape.corner(p, normal, pictures[sign](p))
            for k in range(len(at) - 1):
                for i in range(steps):
                    a = first_corner + k * (steps + 1) + i
                    b, c, d = a + 1, a + steps + 2, a + steps + 1
                    shape.triangles += [(a, b, c), (a, c, d)] if sign > 0 else [(a, c, b), (a, d, c)]
            # Half of the root, of the tip and of the edge at the hinge.
            for line in (at[0], at[-1]):
                for p, q in zip(line, line[1:]):
                    corners = [p, q, (q[0], q[1], 0.0), (p[0], p[1], 0.0)]
                    corners = [c for i, c in enumerate(corners) if math.dist(c, corners[i - 1]) > 1e-6]
                    if len(corners) >= 3:
                        shape.flat(corners, [pictures[sign](c) for c in corners], away_from=(5.8, 3.6, 0.0))
            i = steps if front else 0
            for low, high in zip(at, at[1:]):
                corners = [low[i], high[i], (high[i][0], high[i][1], 0.0), (low[i][0], low[i][1], 0.0)]
                middle = (low[0][0] + 0.1, low[i][1], 0.0) if front else (low[-1][0], low[i][1], 0.0)
                shape.flat(corners, [pictures[sign](c) for c in corners], away_from=middle)
        for sign in (1, -1):
            primitive, old = boards[part, sign]
            kept = Shape()
            if front:  # The long base of the fin stays.
                kept.corners = old.corners
                kept.triangles = [t for t in old.triangles if max(old.corners[i][0][1] for i in t) < 3.0]
            write(model, primitive, joined([kept, halves[sign]]), part.removeprefix("F16C_"))


if __name__ == "__main__":
    main()
