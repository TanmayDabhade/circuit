#!/usr/bin/env python3
"""Derives f16c_lod1.glb and f16c_lod2.glb, which stand in for the detailed F-16C when it is small on screen.

usage: python3 tools/make_f16c_level.py LOD1_OR_2.glb LOD0.glb PICTURE_WIDTH OUTPUT.glb

The inputs come from tools/fix_f16c_lettering.py.

Pictures: the original levels carry pictures as large as those of the detailed model. They are reduced here to at most
PICTURE_WIDTH, by the same averaging that a graphics processor uses for distant surfaces.
Shape: merging triangles mixed up the two sides of thin parts. Wings and tail are shaded as if they were bent, and the
tailplane of LOD2 shows the paint of its lower side on top. These parts have few triangles even in LOD0, so they are taken
from there.

Needs nothing beyond Python 3 and takes about ten seconds.
"""

import hashlib
import json
import struct
import sys

from fix_f16c_lettering import read_png, write_png

# What the names of a part and of its material start with.
THIN_PARTS = (
    ("F16C_", "Flying surfaces"),
    ("F16C_", "Tail"),
    ("F16C_", "Nozzle titanium"),
    ("F16C_Root", "Fuel tanks and stores"),  # Pylons, ventral fins, antennas and the air inlet.
)


class Model:
    def __init__(self, path):
        with open(path, "rb") as file:
            data = file.read()
        size = struct.unpack("<I", data[12:16])[0]
        self.json = json.loads(data[20 : 20 + size])
        binary = data[28 + size :]
        self.bodies = [
            binary[v.get("byteOffset", 0) : v.get("byteOffset", 0) + v["byteLength"]] for v in self.json["bufferViews"]
        ]

    def write(self, path):
        model = self.json
        users = model["accessors"] + model["images"]
        used = sorted({user["bufferView"] for user in users})
        packed = bytearray()
        for index in used:
            view, body = model["bufferViews"][index], self.bodies[index]
            view.update(byteOffset=len(packed), byteLength=len(body))
            packed += body + bytes(-len(body) % 4)
        model["bufferViews"] = [model["bufferViews"][index] for index in used]
        for user in users:
            user["bufferView"] = used.index(user["bufferView"])
        model["buffers"][0]["byteLength"] = len(packed)
        text = json.dumps(model, separators=(",", ":"), ensure_ascii=False).encode()
        text += b" " * (-len(text) % 4)
        with open(path, "wb") as file:
            file.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(packed)))
            file.write(struct.pack("<I4s", len(text), b"JSON") + text)
            file.write(struct.pack("<I4s", len(packed), b"BIN\0") + packed)


def joint_names(model):
    return [model.json["nodes"][index]["name"] for index in model.json["skins"][0]["joints"]]


def primitives(model):
    """The primitives by the part they belong to, which has the same name in every level."""
    found = {}
    for node in model.json["nodes"]:
        if "mesh" in node:
            for primitive in model.json["meshes"][node["mesh"]]["primitives"]:
                material = model.json["materials"][primitive["material"]]["name"]
                found[node["name"].partition("_LOD")[0], material] = primitive
    return found


def take_thin_parts(model, source):
    if joint_names(model) != joint_names(source):
        sys.exit("error: the two levels do not have the same joints")
    taken = {}

    def take(index):
        if index not in taken:
            accessor = source.json["accessors"][index]
            model.json["bufferViews"].append(dict(source.json["bufferViews"][accessor["bufferView"]]))
            model.bodies.append(source.bodies[accessor["bufferView"]])
            model.json["accessors"].append({**accessor, "bufferView": len(model.bodies) - 1})
            taken[index] = len(model.json["accessors"]) - 1
        return taken[index]

    better = primitives(source)
    for part, primitive in primitives(model).items():
        if any(part[0].startswith(name) and part[1].startswith(material) for name, material in THIN_PARTS):
            other = better[part]
            primitive["attributes"] = {name: take(index) for name, index in other["attributes"].items()}
            primitive["indices"] = take(other["indices"])


def drop_unused_accessors(model):
    users = [(p["attributes"], name) for m in model.json["meshes"] for p in m["primitives"] for name in p["attributes"]]
    users += [(p, "indices") for m in model.json["meshes"] for p in m["primitives"]]
    users += [(s, key) for a in model.json["animations"] for s in a["samplers"] for key in ("input", "output")]
    users += [(s, "inverseBindMatrices") for s in model.json["skins"]]
    used = sorted({owner[key] for owner, key in users})
    model.json["accessors"] = [model.json["accessors"][index] for index in used]
    for owner, key in users:
        owner[key] = used.index(owner[key])


def reduced(width, height, rows, factor, is_colour):
    """Averages squares of pixels. Colours are averaged as light, not as the numbers in the file."""

    def to_light(value):
        c = value / 255
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    def from_light(c):
        return round(255 * (12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055))

    table = [to_light(v) for v in range(256)] if is_colour else range(256)
    area = factor * factor
    result = []
    for y in range(0, height, factor):
        row = bytearray(3 * (width // factor))
        block = [[table[v] for v in line] for line in rows[y : y + factor]]
        for channel in range(3):
            columns = [sum(column) for column in zip(*(line[channel::3] for line in block))]
            means = [sum(columns[x : x + factor]) / area for x in range(0, width, factor)]
            row[channel::3] = bytes(from_light(m) if is_colour else round(m) for m in means)
        result.append(row)
    return width // factor, height // factor, result


def reduce_pictures(model, widest):
    for image in model.json["images"]:
        width, height, rows = read_png(model.bodies[image["bufferView"]])
        factor = 1
        while width // factor > widest:
            factor *= 2
        if factor > 1:
            smaller = reduced(width, height, rows, factor, "BaseColor" in image["name"])
            model.bodies[image["bufferView"]] = write_png(*smaller)


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    model = Model(sys.argv[1])
    take_thin_parts(model, Model(sys.argv[2]))
    drop_unused_accessors(model)
    reduce_pictures(model, int(sys.argv[3]))
    model.write(sys.argv[4])
    with open(sys.argv[4], "rb") as file:
        triangles = sum(model.json["accessors"][p["indices"]]["count"] // 3 for p in primitives(model).values())
        print(f"{triangles} triangles. SHA-256 {hashlib.sha256(file.read()).hexdigest()}")


if __name__ == "__main__":
    main()
