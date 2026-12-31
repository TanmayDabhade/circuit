#!/usr/bin/env python3
"""Removes the simple cockpit from the most detailed F-16C model, to make room for the one that game/cockpit builds.

usage: python3 tools/open_f16c_cockpit.py INPUT.glb OUTPUT.glb

The original has boxes for the instrument panel, displays, consoles, stick, throttle and seat. This leaves out every
separate piece under the canopy that is not painted skin. The skin, the canopy, its frame and what is behind the seat
stay. Only lists of triangles get shorter: no vertex moves, and no picture changes. INPUT is the output of
tools/fix_f16c_lettering.py for LOD0. Needs nothing beyond Python 3.
"""

import json
import struct
import sys

BODY_MESH = "Continuous blended fuselage"
SKIN_MATERIAL = "Airframe"
# Under the canopy, in metres in the model's axes: nose -X, up +Y.
LOW = (-4.15, 2.02, -0.45)
HIGH = (-1.15, 3.00, 0.45)
# Pieces that begin farther back than this are not part of the cockpit.
BEHIND_SEAT_X = -1.80
COMPONENT = {5121: "B", 5123: "H", 5125: "I"}


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as file:
        data = bytearray(file.read())
    magic, _, _, json_size, json_kind = struct.unpack("<IIIII", data[:20])
    if magic != 0x46546C67 or json_kind != 0x4E4F534A:
        sys.exit("error: not a binary glTF file")
    model = json.loads(data[20 : 20 + json_size])
    binary = 20 + json_size + 8

    def place(accessor):
        view = model["bufferViews"][accessor["bufferView"]]
        return binary + view.get("byteOffset", 0) + accessor.get("byteOffset", 0), view.get("byteStride", 0)

    removed = 0
    for mesh in model["meshes"]:
        if mesh["name"] != BODY_MESH:
            continue
        kept_primitives = []
        for primitive in mesh["primitives"]:
            if model["materials"][primitive["material"]]["name"].startswith(SKIN_MATERIAL):
                kept_primitives.append(primitive)
                continue
            indices = model["accessors"][primitive["indices"]]
            kind = COMPONENT[indices["componentType"]]
            start, _ = place(indices)
            values = struct.unpack_from(f"<{indices['count']}{kind}", data, start)
            positions = model["accessors"][primitive["attributes"]["POSITION"]]
            first, stride = place(positions)
            points = [struct.unpack_from("<3f", data, first + i * (stride or 12)) for i in range(positions["count"])]

            # Triangles that share a corner belong to one piece.
            parent = {}

            def root(point):
                parent.setdefault(point, point)
                while parent[point] != point:
                    parent[point] = parent[parent[point]]
                    point = parent[point]
                return point

            corners = [tuple(round(value, 5) for value in points[i]) for i in values]
            for i in range(0, len(corners), 3):
                a = root(corners[i])
                parent[root(corners[i + 1])] = a
                parent[root(corners[i + 2])] = a
            front = {}
            for point in parent:
                front[root(point)] = min(point[0], front.get(root(point), point[0]))
            outside = {piece for piece, x in front.items() if x > BEHIND_SEAT_X}
            for point in parent:
                if not all(low <= value <= high for low, value, high in zip(LOW, point, HIGH)):
                    outside.add(root(point))
            kept = []
            for i in range(0, len(values), 3):
                if root(corners[i]) in outside:
                    kept.extend(values[i : i + 3])
                else:
                    removed += 1
            if kept:
                struct.pack_into(f"<{len(kept)}{kind}", data, start, *kept)
                indices["count"] = len(kept)
                kept_primitives.append(primitive)
        mesh["primitives"] = kept_primitives
    if removed == 0:
        sys.exit("error: there is no simple cockpit in this file")

    text = json.dumps(model, separators=(",", ":"), ensure_ascii=False).encode()
    text += b" " * (-len(text) % 4)
    body = data[20 + json_size :]
    with open(sys.argv[2], "wb") as file:
        file.write(struct.pack("<IIIII", magic, 2, 20 + len(text) + len(body), len(text), json_kind))
        file.write(text)
        file.write(body)
    print(f"removed {removed} triangles")


if __name__ == "__main__":
    main()
