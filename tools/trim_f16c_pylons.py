#!/usr/bin/env python3
"""Moves the front of the wing pylons of an F-16C model below the wing.

    python3 tools/trim_f16c_pylons.py IN.glb OUT.glb

In the original the pylons are 1.3 m long and begin 0.4 m ahead of the leading edge and reach up to the middle of the wing, so that from above and
from the cockpit their tops stand in front of it like knives. Here the top begins behind the hinge of the leading edge flap, which
would otherwise drop onto it, and the front slopes forward to just behind the leading edge. They reach 0.45 m further back instead. Only positions change.
"""

import json
import struct
import sys

PYLONS = (1.70, 2.62, 3.72)  # Metres from the middle of the aircraft.
SWEEP = (4.82 - 1.32, 2.717 + 0.22)  # Outwards and backwards along the leading edge, from its inner end.


def leading_edge(z):
    return -0.22 + (abs(z) - 1.32) * SWEEP[1] / SWEEP[0]


def mix(a, b, part):
    return a + (b - a) * part


def hinge(z):
    """Of the leading edge flap, as in aircraft.cfg."""
    return 0.403 + (abs(z) - 1.32) * (2.781 - 0.403) / 3.5


def main():
    source, target = sys.argv[1:]
    with open(source, "rb") as file:
        data = bytearray(file.read())
    length = struct.unpack_from("<I", data, 12)[0]
    model = json.loads(data[20 : 20 + length])
    body = 28 + length
    hull = next(node for node in model["nodes"] if "mesh" in node and node["name"].startswith("F16C_Root"))
    changed = 0
    for primitive in model["meshes"][hull["mesh"]]["primitives"]:
        name = model["materials"][primitive["material"]]["name"]
        if not name.startswith(("Fuel tanks", "Dark mechanical")):
            continue
        entry = model["accessors"][primitive["attributes"]["POSITION"]]
        view = model["bufferViews"][entry["bufferView"]]
        start = body + view.get("byteOffset", 0) + entry.get("byteOffset", 0)
        for i in range(entry["count"]):
            place = start + i * view.get("byteStride", 12)
            x, y, z = struct.unpack_from("<3f", data, place)
            pylon = min(PYLONS, key=lambda p: abs(p - abs(z)))
            edge = leading_edge(pylon)
            if abs(abs(z) - pylon) > 0.08 or not 1.25 < y < 1.85 or not edge - 0.45 < x < edge + 0.95:
                continue
            front, back = edge - 0.40, edge + 0.90
            if name.startswith("Fuel"):
                up = min(max((y - 1.50) / 0.22, 0.0), 1.0)
                first = mix(edge + 0.06, hinge(pylon) + 0.04, up)
                x = first + (x - front) / (back - front) * (edge + 1.35 - first)
                y = min(y, 1.775)  # Inside the wing, which is 0.14 m thick at the root.
            else:
                x += 0.20
            struct.pack_into("<3f", data, place, x, y, z)
            changed += 1
        points = [struct.unpack_from("<3f", data, start + i * view.get("byteStride", 12)) for i in range(entry["count"])]
        entry["min"] = [min(p[k] for p in points) for k in range(3)]
        entry["max"] = [max(p[k] for p in points) for k in range(3)]
    if not changed:
        sys.exit(f"{source} has no pylons where they are expected")
    print(f"{changed} points moved")
    text = json.dumps(model, separators=(",", ":"), ensure_ascii=False).encode()
    text += b" " * (-len(text) % 4)
    rest = bytes(data[20 + length :])
    with open(target, "wb") as file:
        file.write(struct.pack("<4sII", b"glTF", 2, 20 + len(text) + len(rest)))
        file.write(struct.pack("<I4s", len(text), b"JSON") + text + rest)


if __name__ == "__main__":
    main()
