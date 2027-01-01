"""Builds aircraft models from outlines: skins through sections, wings with their control surfaces cut out, doors that are
pieces of the skin, landing gear, paint, and the .glb file. tools/make_f22a.py shows how it is used.

Axes: +X right wing, +Y up from the ground, -Z nose, metres. A drawing is measured in `s`, metres behind the nose tip, and
each aircraft says at which `s` its origin lies. Triangles are counter-clockwise from outside.

Needs nothing beyond Python 3.
"""

import json
import math
import struct
import sys
import zlib

# --- Vectors and curves ---------------------------------------------------------------------------------------------


def add(a, b, scale=1.0):
    return (a[0] + scale * b[0], a[1] + scale * b[1], a[2] + scale * b[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    size = math.sqrt(dot(a, a))
    return (a[0] / size, a[1] / size, a[2] / size) if size > 1e-12 else (0.0, 0.0, 0.0)


def mix(a, b, part):
    return tuple(x + (y - x) * part for x, y in zip(a, b))


def line(points):
    """A function through (x, y) points with straight pieces. Constant beyond the ends."""

    def at(x):
        if x <= points[0][0]:
            return points[0][1]
        for (x0, y0), (x1, y1) in zip(points, points[1:]):
            if x <= x1:
                return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
        return points[-1][1]

    return at


def curve(points):
    """The same, smooth and without overshooting: Fritsch and Carlson's monotone cubic."""
    x = [p[0] for p in points]
    y = [p[1] for p in points]
    slope = [(y[i + 1] - y[i]) / (x[i + 1] - x[i]) for i in range(len(x) - 1)]
    tangent = [slope[0]]
    for a, b in zip(slope, slope[1:]):
        tangent.append(0.0 if a * b <= 0.0 else 2.0 * a * b / (a + b))
    tangent.append(slope[-1])

    def at(value):
        if value <= x[0]:
            return y[0]
        for i in range(len(slope)):
            if value <= x[i + 1]:
                h = x[i + 1] - x[i]
                t = (value - x[i]) / h
                return (
                    y[i] * (1 + 2 * t) * (1 - t) ** 2
                    + h * tangent[i] * t * (1 - t) ** 2
                    + y[i + 1] * t * t * (3 - 2 * t)
                    + h * tangent[i + 1] * t * t * (t - 1)
                )
        return y[-1]

    return at


def spread(start, end, count):
    return [start + (end - start) * i / count for i in range(count + 1)]


def with_breaks(values, breaks):
    """`values` and those of `breaks` that lie between the first and the last of them, in order."""
    low, high = values[0], values[-1]
    found = sorted(set(values) | {b for b in breaks if low < b < high})
    return [v for i, v in enumerate(found) if i == 0 or v - found[i - 1] > 1e-6]


# --- Turns ----------------------------------------------------------------------------------------------------------


def turn_about(axis, angle_rad):
    """A quaternion (x, y, z, w)."""
    a = unit(axis)
    s = math.sin(angle_rad / 2.0)
    return (a[0] * s, a[1] * s, a[2] * s, math.cos(angle_rad / 2.0))


def turn_to(first, second, first_to, second_to):
    """The turn that takes two directions at right angles to two others."""

    def frame(a, b):
        a = unit(a)
        b = unit(add(b, a, -dot(a, b)))
        return a, b, cross(a, b)

    p, q = frame(first, second), frame(first_to, second_to)
    m = [[sum(q[k][r] * p[k][c] for k in range(3)) for c in range(3)] for r in range(3)]
    # The largest of the four components first, so that nothing is divided by a small number.
    trace = m[0][0] + m[1][1] + m[2][2]
    if trace > 0.0:
        w = math.sqrt(1.0 + trace) / 2.0
        return ((m[2][1] - m[1][2]) / (4 * w), (m[0][2] - m[2][0]) / (4 * w), (m[1][0] - m[0][1]) / (4 * w), w)
    i = max(range(3), key=lambda k: m[k][k])
    j, k = (i + 1) % 3, (i + 2) % 3
    big = math.sqrt(1.0 + m[i][i] - m[j][j] - m[k][k]) / 2.0
    out = [0.0, 0.0, 0.0, (m[k][j] - m[j][k]) / (4 * big)]
    out[i] = big
    out[j] = (m[j][i] + m[i][j]) / (4 * big)
    out[k] = (m[k][i] + m[i][k]) / (4 * big)
    return tuple(out)


def turned(point, quaternion, pivot=(0.0, 0.0, 0.0)):
    x, y, z, w = quaternion
    v = sub(point, pivot)
    t = tuple(2.0 * c for c in cross((x, y, z), v))
    return add(pivot, add(add(v, t, w), cross((x, y, z), t)))


# --- Shapes ---------------------------------------------------------------------------------------------------------


class Shape:
    """Triangles, each with the name of its material."""

    def __init__(self, triangles=()):
        self.triangles = list(triangles)

    def __iadd__(self, other):
        self.triangles += other.triangles
        return self

    def triangle(self, a, b, c, paint):
        normal = cross(sub(b, a), sub(c, a))
        if dot(normal, normal) > 1e-16:
            self.triangles.append((a, b, c, paint))

    def quad(self, a, b, c, d, paint):
        self.triangle(a, b, c, paint)
        self.triangle(a, c, d, paint)

    def fan(self, points, paint):
        for b, c in zip(points[1:], points[2:]):
            self.triangle(points[0], b, c, paint)

    def rings(self, rings, paint, closed=False):
        """A skin through rings of equally many points. Seen from outside, points run clockwise if the next ring is
        nearer to the viewer's right."""
        for near, far in zip(rings, rings[1:]):
            count = len(near)
            for i in range(count if closed else count - 1):
                j = (i + 1) % count
                self.quad(near[i], far[i], far[j], near[j], paint)

    def mirrored(self):
        flip = lambda p: (-p[0], p[1], p[2])
        return Shape([(flip(a), flip(c), flip(b), paint) for a, b, c, paint in self.triangles])

    def reversed(self, paint=None):
        return Shape([(a, c, b, paint or old) for a, b, c, old in self.triangles])

    def moved(self, by):
        return Shape([(add(a, by), add(b, by), add(c, by), paint) for a, b, c, paint in self.triangles])

    def mapped(self, function):
        return Shape([(function(a), function(b), function(c), paint) for a, b, c, paint in self.triangles])

    def painted(self, paint):
        return Shape([(a, b, c, paint) for a, b, c, _ in self.triangles])

    def points(self):
        return [p for t in self.triangles for p in t[:3]]

    def cut(self, outline, project, facing):
        """Takes out what lies inside a convex `outline`, counter-clockwise in the plane of `project`, of the skin
        that looks in the direction `facing`. What was taken out is returned."""
        kept, taken = [], []
        for face in self.triangles:
            a, b, c, paint = face
            if paint != "skin" or dot(unit(cross(sub(b, a), sub(c, a))), facing) <= 0.2:
                kept.append(face)
                continue
            inside = [a, b, c]
            outside = []
            for (x0, y0), (x1, y1) in zip(outline, outline[1:] + outline[:1]):

                def side(p):
                    u, v = project(p)
                    return (x1 - x0) * (v - y0) - (y1 - y0) * (u - x0)

                left, right = [], []
                for p, q in zip(inside, inside[1:] + inside[:1]):
                    dp, dq = side(p), side(q)
                    (left if dp >= 0.0 else right).append(p)
                    if dp * dq < 0.0:
                        middle = mix(p, q, dp / (dp - dq))
                        left.append(middle)
                        right.append(middle)
                if len(right) > 2:
                    outside.append(right)
                inside = left
                if len(inside) < 3:
                    break
            if len(inside) < 3:
                kept.append(face)
                continue
            for polygon, target in [(inside, taken)] + [(piece, kept) for piece in outside]:
                shape = Shape()
                shape.fan(polygon, paint)
                target += shape.triangles
        self.triangles = kept
        return Shape(taken)

    def edges(self):
        """The border: pairs of points in the direction of the triangle that they belong to."""
        key = lambda p: tuple(round(v, 5) for v in p)
        seen = {}
        for a, b, c, _ in self.triangles:
            for p, q in ((a, b), (b, c), (c, a)):
                seen[key(p), key(q)] = (p, q)
        return [pair for (p, q), pair in seen.items() if (q, p) not in seen]

    def corner_normals(self, crease_deg=38.0):
        """For each corner of each triangle: the mean over the faces that meet there without an edge between."""
        limit = math.cos(math.radians(crease_deg))
        key = lambda p: (round(p[0], 4), round(p[1], 4), round(p[2], 4))
        faces, around = [], {}
        for a, b, c, _ in self.triangles:
            weighted = cross(sub(b, a), sub(c, a))
            faces.append((unit(weighted), weighted))
            for p in (a, b, c):
                around.setdefault(key(p), []).append(len(faces) - 1)
        found = []
        for index, triangle in enumerate(self.triangles):
            corners = []
            for p in triangle[:3]:
                total = (0.0, 0.0, 0.0)
                for other in around[key(p)]:
                    if dot(faces[index][0], faces[other][0]) > limit:
                        total = add(total, faces[other][1])
                corners.append(unit(total))
            found.append(corners)
        return found

    def thickened(self, depth, paint):
        """A plate: this skin, its back `depth` below, and its rim."""
        normals = {}
        for triangle, corners in zip(self.triangles, self.corner_normals(60.0)):
            for p, n in zip(triangle[:3], corners):
                normals[tuple(round(v, 5) for v in p)] = n
        back = lambda p: add(p, normals[tuple(round(v, 5) for v in p)], -depth)
        plate = Shape(self.triangles)
        plate += self.mapped(back).reversed(paint)
        for p, q in self.edges():
            plate.quad(p, back(p), back(q), q, paint)
        return plate

    def bay(self, inward, paint):
        """The room behind this piece of skin once it is taken out: its walls and its back, seen from outside."""
        room = self.moved(inward).painted(paint)
        for p, q in self.edges():
            room.quad(p, q, add(q, inward), add(p, inward), paint)
        return room


def rod(a, b, radius, paint, sides=10, radius_end=None):
    shape = Shape()
    axis = unit(sub(b, a))
    x = unit(cross(axis, (0.0, 1.0, 0.0) if abs(axis[1]) < 0.9 else (1.0, 0.0, 0.0)))
    y = cross(axis, x)
    end = radius if radius_end is None else radius_end
    around = [(math.cos(2 * math.pi * i / sides), math.sin(2 * math.pi * i / sides)) for i in range(sides)]
    first = [add(add(a, x, radius * c), y, radius * s) for c, s in around]
    last = [add(add(b, x, end * c), y, end * s) for c, s in around]
    for i in range(sides):
        j = (i + 1) % sides
        shape.quad(first[i], first[j], last[j], last[i], paint)
    shape.fan(first[::-1], paint)
    shape.fan(last, paint)
    return shape


def tube(path, radius, paint, sides, across=(0.0, 1.0, 0.0), closed=False):
    """A bent rod in one piece: separate rods would leave notches between them. `across` is never along the path."""
    rings = []
    for i, p in enumerate(path):
        before = path[i - 1] if i or closed else p
        after = path[(i + 1) % len(path)] if i + 1 < len(path) or closed else p
        u = unit(cross(sub(after, before), across))
        v = unit(cross(u, sub(after, before)))
        turn = [2 * math.pi * k / sides for k in range(sides)]
        rings.append([add(add(p, u, radius * math.cos(a)), v, radius * math.sin(a)) for a in turn])
    shape = Shape()
    shape.rings(rings + rings[:1] if closed else rings, paint, closed=True)
    return shape


def smooth_outline(half, detail, pointed=False):
    """The right half of a symmetric outline from its front on the centreline to its back, (w, s), as a smooth and convex
    curve through the given points. `pointed` leaves a corner behind."""
    flip = lambda p: (-p[0], p[1])
    last = (2 * half[-1][0] - half[-2][0], 2 * half[-1][1] - half[-2][1]) if pointed else flip(half[-2])
    line_of = [flip(half[1])] + half + [last]
    steps = {0: 6, 1: 3, 2: 1}[detail]
    points = []
    for a, b, c, d in zip(line_of, line_of[1:], line_of[2:], line_of[3:]):
        knots = [0.0]
        for p, q in ((a, b), (b, c), (c, d)):  # Centripetal Catmull-Rom, which makes no loops.
            knots.append(knots[-1] + math.hypot(q[0] - p[0], q[1] - p[1]) ** 0.5)
        for i in range(steps):
            x = knots[1] + (knots[2] - knots[1]) * i / steps
            blend = lambda p, q, k, m: mix(p, q, (x - knots[k]) / (knots[m] - knots[k]))
            low, mid, high = blend(a, b, 0, 1), blend(b, c, 1, 2), blend(c, d, 2, 3)
            points.append(blend(blend(low, mid, 0, 2), blend(mid, high, 1, 3), 1, 2))
    points.append(half[-1])
    points = [(max(w, 0.0), s) for w, s in points]
    bent = True
    while bent:  # Shape.cut needs a convex outline.
        bent = False
        for i in range(1, len(points) - 1):
            (w0, s0), (w1, s1), (w2, s2) = points[i - 1 : i + 2]
            if (w1 - w0) * (s2 - s0) - (s1 - s0) * (w2 - w0) < -1e-12 or s2 <= s1:
                del points[i]
                bent = True
                break
    return points


def flame_holder(middle, radius, sides):
    """What can be seen deep inside a nozzle: two rings and the cone behind the turbine."""
    shape = Shape()
    ring = lambda r, z: [add(middle, (-r * math.cos(2 * math.pi * i / sides), r * math.sin(2 * math.pi * i / sides), z)) for i in range(sides)]
    for r in (0.42 * radius, 0.78 * radius):
        shape.rings([ring(r - 0.03 * radius, 0.0), ring(r - 0.06 * radius, 0.05), ring(r + 0.06 * radius, 0.05), ring(r + 0.03 * radius, 0.0)], "nozzle", closed=True)
    shape += shape.reversed()
    cone = Shape()
    cone.rings([ring(0.30 * radius, 0.0), ring(0.02 * radius, 0.35 * radius)], "nozzle", closed=True)
    shape += cone
    shape += cone.reversed()
    return shape


def box(low, high, paint):
    shape = Shape()
    x0, y0, z0 = low
    x1, y1, z1 = high
    p = lambda i: (x1 if i & 1 else x0, y1 if i & 2 else y0, z1 if i & 4 else z0)
    for a, b, c, d in ((0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)):
        shape.quad(p(a), p(b), p(c), p(d), paint)
    return shape


def wheel(centre, axle, radius, width, detail):
    """A tyre with its hub. `axle` has unit length."""
    sides = {0: 28, 1: 16, 2: 10}[detail]
    shape = Shape()
    x = unit(cross(axle, (0.0, 0.0, 1.0)))
    y = cross(axle, x)
    half = width / 2.0
    profile = [(0.0, -0.55, "metal"), (0.56, -0.55, "metal"), (0.60, -0.92, "tyre"), (0.86, -1.0, "tyre")]
    profile += [(0.98, -0.62, "tyre"), (1.0, 0.0, "tyre"), (0.98, 0.62, "tyre"), (0.86, 1.0, "tyre")]
    profile += [(0.60, 0.92, "metal"), (0.56, 0.55, "metal"), (0.0, 0.55, "metal")]
    rings = []
    for r, along, _ in profile:
        ring = []
        for i in range(sides):
            angle = 2 * math.pi * i / sides
            point = add(centre, axle, along * half)
            ring.append(add(add(point, x, r * radius * math.cos(angle)), y, r * radius * math.sin(angle)))
        rings.append(ring)
    for (near, far), (_, _, paint) in zip(zip(rings, rings[1:]), profile):
        for i in range(sides):
            j = (i + 1) % sides
            shape.quad(near[i], near[j], far[j], far[i], paint)
    return shape


def arresting_hook(pivot, tip, sides, striped=False):
    """The stowed hook from its joint back to its end: the shape, its hinge, and the angle that brings the end to the ground.
    The joint of a hook sits on the centreline."""
    bar = mix(pivot, tip, 0.93)
    shape = rod(add(pivot, (-0.07, 0, 0)), add(pivot, (0.07, 0, 0)), 0.045, "metal", sides)
    bands = 8 if striped else 1
    for i in range(bands):  # Black and white, so that the landing signal officer sees it.
        shape += rod(mix(pivot, bar, i / bands), mix(pivot, bar, (i + 1) / bands), 0.036, ("white", "tyre")[i % 2] if striped else "metal", sides)
    # The claw: wide, and open in front so that the cable slips in.
    shape += box(add(bar, (-0.05, -0.055, -0.02)), add(tip, (0.05, 0.035, 0.0)), "metal")
    shape += box(add(bar, (-0.05, -0.085, 0.07)), add(tip, (0.05, -0.055, 0.0)), "metal")
    length = math.hypot(tip[1] - pivot[1], tip[2] - pivot[2])
    down = math.asin((pivot[1] - 0.09) / length) - math.asin((pivot[1] - tip[1]) / length)
    hinge = (add(pivot, (-0.1, 0, 0)), add(pivot, (0.1, 0, 0)))
    return shape, *hinge, 0, round(math.degrees(down), 1)


class Wing:
    """A thin surface over a plane of `h`, along the span, and `s`, backwards: wings, tailplanes, fins.

    `leading` and `trailing` are lists of (h, s). `place` takes (h, s, up) to the model, where `up` is the distance above
    the middle plane. `thickness` is the largest thickness as a part of the chord."""

    def __init__(self, leading, trailing, thickness, place, detail, paint="skin"):
        self.leading, self.trailing = line(leading), line(trailing)
        self.breaks = [h for h, _ in leading + trailing]
        self.thickness, self.place, self.paint = thickness, place, paint
        self.steps = {0: 10, 1: 5, 2: 3}[detail]
        self.rows = {0: 6, 1: 2, 2: 1}[detail]

    def up(self, h, s):
        front, back = self.leading(h), self.trailing(h)
        part = min(max((s - front) / max(back - front, 1e-9), 0.0), 1.0)
        # Rounded in front, thickest at 40 %, straight to a thin rear edge.
        half = math.sqrt(part / 0.4) * (1.5 - 0.5 * part / 0.4) if part < 0.4 else 1.0 - 0.94 * ((part - 0.4) / 0.6) ** 1.4
        thickness = self.thickness(h) if callable(self.thickness) else self.thickness
        return 0.5 * thickness * (back - front) * half

    def panel(self, h0, h1, front=None, back=None):
        """The piece between two span positions and two lines (h, s) across the chord, closed all around."""
        front = line(front) if front else self.leading
        back = line(back) if back else self.trailing
        shape = Shape()
        columns = with_breaks(spread(h0, h1, self.rows), self.breaks)
        upper, lower = [], []
        for h in columns:
            # Closer together in front, where the section is round.
            parts = [(i / self.steps) ** 1.7 for i in range(self.steps + 1)]
            values = [front(h) + (back(h) - front(h)) * p for p in parts]
            upper.append([self.place(h, s, self.up(h, s)) for s in values])
            lower.append([self.place(h, s, -self.up(h, s)) for s in values])
        for i in range(len(columns) - 1):
            for j in range(self.steps):
                shape.quad(upper[i][j], upper[i][j + 1], upper[i + 1][j + 1], upper[i + 1][j], self.paint)
                shape.quad(lower[i][j], lower[i + 1][j], lower[i + 1][j + 1], lower[i][j + 1], self.paint)
            shape.quad(upper[i][0], upper[i + 1][0], lower[i + 1][0], lower[i][0], self.paint)
            shape.quad(upper[i][-1], lower[i][-1], lower[i + 1][-1], upper[i + 1][-1], self.paint)
        for column, flip in ((0, False), (-1, True)):
            for j in range(self.steps):
                p = [upper[column][j], lower[column][j], lower[column][j + 1], upper[column][j + 1]]
                shape.quad(*(p[::-1] if flip else p), self.paint)
        # `place` may turn the plane over, as for a left wing.
        a, b, c = self.place(0, 0, 0), self.place(1, 0, 0), self.place(0, 1, 0)
        up = self.place(0, 0, 1)
        if dot(cross(sub(c, a), sub(b, a)), sub(up, a)) < 0.0:
            shape = shape.reversed()
        return shape


# --- Paint ----------------------------------------------------------------------------------------------------------

# Each letter as lines on a field 4 wide and 6 high, x to the right and y down, with corners cut like stencilled codes.
LETTERS = {
    "0": [[(1, 0), (3, 0), (4, 1), (4, 5), (3, 6), (1, 6), (0, 5), (0, 1), (1, 0)]],
    "1": [[(1, 1), (2, 0), (2, 6)]],
    "2": [[(0, 1), (1, 0), (3, 0), (4, 1), (4, 2.3), (0, 6), (4, 6)]],
    "3": [[(0, 1), (1, 0), (3, 0), (4, 1), (4, 2), (3, 3), (1.5, 3)], [(3, 3), (4, 4), (4, 5), (3, 6), (1, 6), (0, 5)]],
    "4": [[(3, 6), (3, 0), (0, 4.2), (4, 4.2)]],
    "5": [[(4, 0), (0, 0), (0, 2.5), (3, 2.5), (4, 3.5), (4, 5), (3, 6), (1, 6), (0, 5)]],
    "8": [[(1, 3), (0, 2), (0, 1), (1, 0), (3, 0), (4, 1), (4, 2), (3, 3), (1, 3), (0, 4), (0, 5), (1, 6), (3, 6), (4, 5), (4, 4), (3, 3)]],
    "A": [[(0, 6), (0, 2), (2, 0), (4, 2), (4, 6)], [(0, 4), (4, 4)]],
    "C": [[(4, 1), (3, 0), (1, 0), (0, 1), (0, 5), (1, 6), (3, 6), (4, 5)]],
    "F": [[(4, 0), (0, 0), (0, 6)], [(0, 3), (3, 3)]],
    "H": [[(0, 0), (0, 6)], [(4, 0), (4, 6)], [(0, 3), (4, 3)]],
    "L": [[(0, 0), (0, 6), (4, 6)]],
    "N": [[(0, 6), (0, 0), (4, 6), (4, 0)]],
    "R": [[(0, 6), (0, 0), (3, 0), (4, 1), (4, 2), (3, 3), (0, 3)], [(2, 3), (4, 6)]],
    "S": [[(4, 1), (3, 0), (1, 0), (0, 1), (0, 2), (1, 3), (3, 3), (4, 4), (4, 5), (3, 6), (1, 6), (0, 5)]],
    "U": [[(0, 0), (0, 5), (1, 6), (3, 6), (4, 5), (4, 0)]],
    "V": [[(0, 0), (2, 6), (4, 0)]],
    "Y": [[(0, 0), (2, 3), (4, 0)], [(2, 3), (2, 6)]],
}


class Sheet:
    """A picture with few colours. Positions are metres: `u` to the right of `origin`, `v` down from it."""

    def __init__(self, size_px, per_metre, origin, colors):
        self.width, self.height = size_px
        self.scale, self.origin = per_metre, origin
        self.names = list(colors)
        self.colors = [colors[name] for name in self.names]
        self.rows = [bytearray(self.width) for _ in range(self.height)]

    def pixel(self, point):
        return ((point[0] - self.origin[0]) * self.scale, (point[1] - self.origin[1]) * self.scale)

    def uv(self, point):
        x, y = self.pixel(point)
        return (x / self.width, y / self.height)

    def fill(self, points, color):
        index = self.names.index(color)
        corners = [self.pixel(p) for p in points]
        low = max(int(min(y for _, y in corners)), 0)
        high = min(int(max(y for _, y in corners)) + 1, self.height)
        for row in range(low, high):
            y = row + 0.5
            hits = []
            for (x0, y0), (x1, y1) in zip(corners, corners[1:] + corners[:1]):
                if (y0 <= y) != (y1 <= y):
                    hits.append(x0 + (x1 - x0) * (y - y0) / (y1 - y0))
            hits.sort()
            for a, b in zip(hits[::2], hits[1::2]):
                a, b = max(int(a + 0.5), 0), min(int(b + 0.5), self.width)
                if b > a:
                    self.rows[row][a:b] = bytes([index]) * (b - a)

    def stroke(self, points, width, color, closed=False):
        for (x0, y0), (x1, y1) in zip(points, points[1:] + (points[:1] if closed else [])):
            size = math.hypot(x1 - x0, y1 - y0)
            if size < 1e-9:
                continue
            dx, dy = (x1 - x0) / size * width / 2, (y1 - y0) / size * width / 2
            self.fill(
                [
                    (x0 - dx - dy, y0 - dy + dx),
                    (x1 + dx - dy, y1 + dy + dx),
                    (x1 + dx + dy, y1 + dy - dx),
                    (x0 - dx + dy, y0 - dy - dx),
                ],
                color,
            )

    def saw(self, start, end, tooth, width, color):
        """A panel edge with teeth, which do not reflect a radar back."""
        size = math.hypot(end[0] - start[0], end[1] - start[1])
        count = max(2 * round(size / tooth / 2), 2)
        out = ((start[1] - end[1]) / size * tooth / 2, (end[0] - start[0]) / size * tooth / 2)
        points = []
        for i in range(count + 1):
            u, v = mix(start, end, i / count)
            points.append((u + out[0] * (i % 2), v + out[1] * (i % 2)))
        self.stroke(points, width, color)

    def text(self, place, height, text, color, right=(1.0, 0.0), down=(0.0, 1.0)):
        """`place` is the upper left corner."""
        cell = height / 7.0
        for number, letter in enumerate(text):
            for points in ([] if letter == " " else LETTERS[letter]):
                where = lambda x, y: tuple(
                    place[k] + ((6 * number + x + 0.5) * right[k] + (y + 0.5) * down[k]) * cell for k in (0, 1)
                )
                self.stroke([where(x, y) for x, y in points], 1.05 * cell, color)

    def star(self, centre, radius, dark, light, up=(0.0, -1.0)):
        """The national insignia in two shades: a star in a disc with bars."""
        side = (-up[1], up[0])
        at = lambda x, y: (centre[0] + side[0] * x + up[0] * y, centre[1] + side[1] * x + up[1] * y)
        r = radius
        self.fill([at(-2.05 * r, 0.28 * r), at(2.05 * r, 0.28 * r), at(2.05 * r, -0.28 * r), at(-2.05 * r, -0.28 * r)], dark)
        inner = [at(-1.95 * r, 0.18 * r), at(1.95 * r, 0.18 * r), at(1.95 * r, -0.18 * r), at(-1.95 * r, -0.18 * r)]
        self.fill(inner, light)
        self.fill([at(r * math.sin(a), r * math.cos(a)) for a in [2 * math.pi * i / 32 for i in range(32)]], dark)
        points = []
        for i in range(10):
            size = r * (0.94 if i % 2 == 0 else 0.36)
            points.append(at(size * math.sin(math.pi * i / 5), size * math.cos(math.pi * i / 5)))
        self.fill(points, light)

    def halved(self):
        half = Sheet((self.width // 2, self.height // 2), self.scale / 2, self.origin, dict(zip(self.names, self.colors)))
        half.rows = [row[::2] for row in self.rows[::2]]
        return half

    def png(self):
        raw = b"".join(b"\0" + bytes(row) for row in self.rows)
        chunk = lambda kind, body: (
            struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
        )
        palette = b"".join(bytes(color) for color in self.colors)
        header = struct.pack(">IIBBBBB", self.width, self.height, 8, 3, 0, 0, 0)
        return (
            b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", header)
            + chunk(b"PLTE", palette)
            + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b"")
        )


# --- The file -------------------------------------------------------------------------------------------------------


class Model:
    """Named parts. A part turns with its parent."""

    def __init__(self, materials, sheets):
        """`materials`: name to glTF material. `sheets`: name to (Sheet, function from a point to its place there). Faces
        painted "skin" take the sheet "top", "under", "left" or "right" that they face."""
        self.materials, self.sheets, self.parts = materials, sheets, []

    def part(self, name, shape, parent=None):
        self.parts.append((name, shape, parent))

    def triangles(self):
        return sum(len(shape.triangles) for _, shape, _ in self.parts)

    def sheet_for(self, normal):
        if normal[1] > 0.5:
            return "top"
        if normal[1] < -0.5:
            return "under"
        return "left" if normal[0] < 0.0 else "right"

    def write(self, path):
        body = bytearray()
        views, accessors, meshes, nodes, used = [], [], [], [], []

        def view(data, target=None):
            views.append({"buffer": 0, "byteOffset": len(body), "byteLength": len(data)})
            if target:
                views[-1]["target"] = target
            body.extend(data + bytes(-len(data) % 4))
            return len(views) - 1

        def accessor(values, kind):
            data = b"".join(struct.pack(f"<{len(v)}f", *v) for v in values)
            entry = {"bufferView": view(data, 34962), "componentType": 5126, "count": len(values), "type": kind}
            if kind == "VEC3":
                stored = [struct.unpack("<3f", struct.pack("<3f", *v)) for v in values]
                entry["min"] = [min(v[i] for v in stored) for i in range(3)]
                entry["max"] = [max(v[i] for v in stored) for i in range(3)]
            accessors.append(entry)
            return len(accessors) - 1

        names = [name for name, _, _ in self.parts]
        for name, shape, parent in self.parts:
            node = {"name": name}
            children = [names.index(child) for child, _, above in self.parts if above == name]
            if children:
                node["children"] = children
            groups = {}
            for triangle, corners in zip(shape.triangles, shape.corner_normals()):
                a, b, c, paint = triangle
                face = unit(cross(sub(b, a), sub(c, a)))
                key = self.sheet_for(face) if paint == "skin" else paint
                vertices, order = groups.setdefault(key, ({}, []))
                for point, normal in zip((a, b, c), corners):
                    uv = self.sheets[key][0].uv(self.sheets[key][1](point)) if key in self.sheets else (0.0, 0.0)
                    vertex = tuple(round(v, 5) + 0.0 for v in point + normal + uv)
                    order.append(vertices.setdefault(vertex, len(vertices)))
            primitives = []
            for key, (vertices, order) in groups.items():
                if key not in used:
                    used.append(key)
                rows = list(vertices)
                wide = len(rows) > 65535
                indices = view(struct.pack(f"<{len(order)}{'I' if wide else 'H'}", *order), 34963)
                kind = 5125 if wide else 5123
                accessors.append({"bufferView": indices, "componentType": kind, "count": len(order), "type": "SCALAR"})
                primitive = {"indices": len(accessors) - 1, "material": used.index(key)}
                primitive["attributes"] = {
                    "POSITION": accessor([row[:3] for row in rows], "VEC3"),
                    "NORMAL": accessor([row[3:6] for row in rows], "VEC3"),
                    "TEXCOORD_0": accessor([row[6:] for row in rows], "VEC2"),
                }
                primitives.append(primitive)
            if primitives:
                node["mesh"] = len(meshes)
                meshes.append({"name": name, "primitives": primitives})
            nodes.append(node)

        images, materials = [], []
        pictures = {}
        for key in used:
            material = json.loads(json.dumps(self.materials["skin" if key in self.sheets else key]))
            material["name"] = key
            if key in self.sheets:
                sheet = self.sheets[key][0]
                if id(sheet) not in pictures:
                    pictures[id(sheet)] = len(images)
                    images.append({"bufferView": view(sheet.png()), "mimeType": "image/png"})
                material["pbrMetallicRoughness"]["baseColorTexture"] = {"index": pictures[id(sheet)]}
            materials.append(material)
        document = {
            "asset": {"version": "2.0", "generator": "tools/airframe.py"},
            "scene": 0,
            "scenes": [{"nodes": [i for i, (_, _, parent) in enumerate(self.parts) if parent is None]}],
            "nodes": nodes,
            "meshes": meshes,
            "materials": materials,
            "accessors": accessors,
            "images": images,
            "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 33071, "wrapT": 33071}],
            "textures": [{"sampler": 0, "source": i} for i in range(len(images))],
            "bufferViews": views,
            "buffers": [{"byteLength": len(body)}],
        }
        text = json.dumps(document, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        with open(path, "wb") as file:
            file.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(body)))
            file.write(struct.pack("<I4s", len(text), b"JSON") + text)
            file.write(struct.pack("<I4s", len(body), b"BIN\0") + body)


def plain(color, metallic=0.0, roughness=0.6, alpha=1.0, double_sided=False):
    """`color` is linear, 0 to 1."""
    material = {
        "pbrMetallicRoughness": {
            "baseColorFactor": [*color, alpha],
            "metallicFactor": metallic,
            "roughnessFactor": roughness,
        }
    }
    if alpha < 1.0:
        material["alphaMode"] = "BLEND"
    if double_sided:
        material["doubleSided"] = True
    return material


def materials(glass):
    """What aircraft are made of. `glass` is the colour of the canopy."""
    return {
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
        "glass": plain(glass, 0.0, 0.10, 0.20, True),
    }


def wrapped(sheets, detail, origin_s):
    """How four sheets lie on the model: seen from above, from below, and from both sides. The nose points left, on the
    right side to the right."""
    for _ in range(detail):
        sheets = {name: sheet.halved() for name, sheet in sheets.items()}
    s = lambda p: p[2] + origin_s
    return {
        "top": (sheets["top"], lambda p: (s(p), p[0])),
        "under": (sheets["under"], lambda p: (s(p), abs(p[0]))),
        "left": (sheets["left"], lambda p: (s(p), -p[1])),
        "right": (sheets["right"], lambda p: (-s(p), -p[1])),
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


class Assembly:
    """An aircraft of which the right half is built: parts whose names end in _R get a copy on the left."""

    def __init__(self, materials, sheets):
        self.model = Model(materials, sheets)
        self.parts = {}
        # Name, pivot, and the turn as a quaternion from what the file shows to stowed gear or open bays.
        self.gear, self.bays = [], []
        # What moves with the speed brake or the arresting hook and is not one of a pair of control surfaces: name to its
        # shape, the two ends of its hinge, and its angles with the brake open and with the hook down.
        self.others = {}

    def opening(self, skin, outlines, project, facing, inward, leaves, kind):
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
                self.gear.append((name, hinge_a, (-turn[0], -turn[1], -turn[2], turn[3])))
            elif kind == "hook":
                self.others[name] = (plate, hinge_a, hinge_b, 0, open_deg)
                continue
            elif kind == "brake":
                self.others[name] = (plate, hinge_a, hinge_b, open_deg, 0)
                continue
            else:
                self.bays.append((name, hinge_a, turn))
            self.parts[name] = plate

    def finish(self, fixed, movers):
        """The model of what does not move, the pairs of surfaces that do, and the parts."""
        self.model.part("Airframe", fixed)
        flip_turn = lambda q: (q[0], -q[1], -q[2], q[3])
        flip = lambda p: (-p[0], p[1], p[2])
        for name, (shape, a, b, brake, hook) in list(self.others.items()):
            if name.endswith("_R"):  # Mirrored, with the ends changed over, the same angle is the mirrored turn.
                self.others[name[:-2] + "_L"] = (shape.mirrored(), flip(b), flip(a), brake, hook)
        for name, (shape, *_) in self.others.items():
            self.model.part(name, shape)
        for name, shape in movers.items():
            self.model.part(name + "_L", shape.mirrored())
            self.model.part(name + "_R", shape)
        for name in list(self.parts):
            if name.endswith("_R") and name[:-2] + "_L" not in self.parts:
                self.parts[name[:-2] + "_L"] = self.parts[name].mirrored()
                for group in (self.gear, self.bays):
                    group += [(name[:-2] + "_L", flip(p), flip_turn(q)) for n, p, q in group if n == name]
        for name, shape in self.parts.items():
            parent = name.replace("Wheel", "Gear") if name.startswith("Wheel") else None
            self.model.part(name, shape, parent)
        return self.model

    def describe(self, hinges):
        """Prints the moving parts for aircraft.cfg. A hinge has two ends, for the right side from the inside to the outside
        or from the bottom to the top, and degrees at full elevator, aileron, rudder, trailing and leading flaps."""
        number = lambda values, digits: " ".join(f"{v:.{digits}f}" for v in (round(v, digits) + 0.0 for v in values))
        names = [f"{name}_{side}" for name in hinges for side in "LR"] + list(self.others)
        print("model.surfaces = " + " ".join(names) + "\n")
        for name, (a, b, (elevator, aileron, rudder, trailing, leading, *brake)) in hinges.items():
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
                if brake:  # Both rudders turn outwards, other surfaces the same way.
                    values["speed_brake_deg"] = brake[0] * (-1 if name == "Rudder" and side == "L" else 1)
                print(f"surface.{name}_{side}.hinge_a_m = {number(first, 4)}")
                print(f"surface.{name}_{side}.hinge_b_m = {number(second, 4)}")
                for key, value in values.items():
                    print(f"surface.{name}_{side}.{key} = {value + 0:g}")
                print()
        for name, (_, a, b, brake, hook) in self.others.items():
            print(f"surface.{name}.hinge_a_m = {number(a, 4)}")
            print(f"surface.{name}.hinge_b_m = {number(b, 4)}")
            for key in ("elevator_deg", "aileron_deg", "rudder_deg", "trailing_flap", "leading_flap"):
                print(f"surface.{name}.{key} = 0")
            print(f"surface.{name}.speed_brake_deg = {brake:g}")
            print(f"surface.{name}.hook_deg = {hook:g}\n")
        for title, group in (("gear", self.gear), ("bay", self.bays)):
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


def main(arguments, usage, aircraft_id, build):
    if len(arguments) != 2:
        sys.exit(usage)
    for level in (0, 1, 2):
        made = build(level, level == 0)
        made.write(f"{arguments[1]}/{aircraft_id}_lod{level}.glb")
        print(f"level {level}: {made.triangles()} triangles", file=sys.stderr)
