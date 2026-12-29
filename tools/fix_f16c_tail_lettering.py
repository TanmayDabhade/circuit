#!/usr/bin/env python3
"""Derives assets/aircraft/f16c/f16c_lod0.glb from the original F-16C model.

usage: python3 tools/fix_f16c_tail_lettering.py F16C_Refined_LOD0.glb OUTPUT.glb

The original maps one picture onto both sides of the fin and rudder, so its lettering is mirrored on the right. This gives
the right side its own copy of that picture with only the lettering turned round; stripe, panel lines and hinge line stay
where they are. No geometry changes. The original file is only read. Needs nothing beyond Python 3.
"""

import copy
import hashlib
import json
import struct
import sys
import zlib

ORIGINAL_SHA256 = "7504b333216ae6b6db922ad2718a97842cfd46b8c1e4c419a5d251515f931c69"
TAIL_MATERIAL = "Tail \u2022 USAF markings"
TAIL_IMAGE = "Tail_BaseColor"
LETTERING_RGB = (51, 63, 76)
HINGE_RGB = (76, 88, 99)
HINGE_LINE = ((859, 40), (612, 984))
# Groups that are turned round as a unit, in pixels: left, top, right, bottom. "AF 91" then comes before "412" on both sides.
LETTERING_BOXES = ((560, 390, 762, 520), (550, 655, 805, 775))


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if pa <= pb and pa <= pc else b if pb <= pc else c


def read_png(data):
    """Returns width, height and rows of RGB bytes. Handles the 8-bit, non-interlaced RGB files in this model."""
    width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", data[16:29])
    if (depth, colour, interlace) != (8, 2, 0):
        sys.exit("error: the tail texture is not a plain 8-bit RGB PNG")
    packed, at = b"", 8
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at : at + 8])
        if kind == b"IDAT":
            packed += data[at + 8 : at + 8 + size]
        at += size + 12
    raw, stride = zlib.decompress(packed), width * 3
    rows, above = [], bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        method, row = raw[start], bytearray(raw[start + 1 : start + 1 + stride])
        for i in range(stride):
            a = row[i - 3] if i >= 3 else 0
            b, c = above[i], above[i - 3] if i >= 3 else 0
            row[i] = (row[i] + (0, a, b, (a + b) // 2, paeth(a, b, c))[method]) & 255
        rows.append(row)
        above = row
    return width, height, rows


def write_png(width, height, rows):
    raw, above = bytearray(), bytes(width * 3)
    for row in rows:
        raw.append(2)  # Each row stored as its difference from the one above.
        raw += bytes((x - y) & 255 for x, y in zip(row, above))
        above = row

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")


def on_hinge_line(x, y, reach=1.0):
    (x0, y0), (x1, y1) = HINGE_LINE
    return y0 <= y <= y1 and abs(x - (x0 + (x1 - x0) * (y - y0) / (y1 - y0))) <= reach


def turn_lettering_round(rows):
    for left, top, right, bottom in LETTERING_BOXES:
        # Lettering is darker than every line it crosses; two more pixels take in its soft edges.
        core = {(x, y) for y in range(top, bottom) for x in range(left, right) if rows[y][3 * x] < 66}
        if not core:
            sys.exit("error: no lettering where it was expected")
        mask = {(x + i, y + j) for x, y in core for i in range(-2, 3) for j in range(-2, 3)}
        coverage = {}
        for y in range(top - 2, bottom + 2):
            x = left - 2
            while x < right + 2:
                if (x, y) not in mask:
                    x += 1
                    continue
                end = x
                while (end, y) in mask:
                    end += 1
                # Rebuild the paint underneath from either side. Panel lines run along rows and so survive.
                # The slanting hinge line does not, so look past it and draw it again.
                near, far = x - 1, end
                while on_hinge_line(near, y, 3.0) or (near, y) in mask:
                    near -= 1
                while on_hinge_line(far, y, 3.0) or (far, y) in mask:
                    far += 1
                before = rows[y][3 * near : 3 * near + 3]
                after = rows[y][3 * far : 3 * far + 3]
                for i in range(x, end):
                    t = (i - x + 1) / (end - x + 1)
                    paint = [round(p + (q - p) * t) for p, q in zip(before, after)]
                    span = paint[0] - LETTERING_RGB[0]
                    alpha = (paint[0] - rows[y][3 * i]) / span if span > 0 else 0.0
                    if (i, y) not in core and on_hinge_line(i, y, 2.0):
                        alpha = 0.0  # The line, not the edge of a letter.
                    coverage[(i, y)] = min(max(alpha, 0.0), 1.0)
                    rows[y][3 * i : 3 * i + 3] = bytes(HINGE_RGB if on_hinge_line(i, y) else paint)
                x = end
        first = min(x for x, _ in core)
        last = max(x for x, _ in core)
        for (x, y), alpha in coverage.items():
            target = 3 * (first + last - x)
            under = rows[y][target : target + 3]
            rows[y][target : target + 3] = bytes(
                round(u + (c - u) * alpha) for u, c in zip(under, LETTERING_RGB)
            )


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as file:
        data = file.read()
    if hashlib.sha256(data).hexdigest() != ORIGINAL_SHA256:
        sys.exit("error: this is not the original F16C_Refined_LOD0.glb")
    json_size = struct.unpack("<I", data[12:16])[0]
    model = json.loads(data[20 : 20 + json_size])
    binary_at = 20 + json_size
    binary = bytearray(data[binary_at + 8 : binary_at + 8 + struct.unpack("<I", data[binary_at : binary_at + 4])[0]])

    def append(body, **properties):
        binary.extend(bytes(-len(binary) % 4))
        model["bufferViews"].append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(body), **properties})
        binary.extend(body)
        return len(model["bufferViews"]) - 1

    def read(index, code, count):
        accessor = model["accessors"][index]
        view = model["bufferViews"][accessor["bufferView"]]
        at = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        size = struct.calcsize("<" + code * count)
        step = view.get("byteStride", size)
        return [struct.unpack_from("<" + code * count, binary, at + i * step) for i in range(accessor["count"])]

    image = next(i for i in model["images"] if i["name"] == TAIL_IMAGE)
    view = model["bufferViews"][image["bufferView"]]
    width, height, rows = read_png(bytes(binary[view["byteOffset"] : view["byteOffset"] + view["byteLength"]]))
    turn_lettering_round(rows)
    picture = append(write_png(width, height, rows))
    model["images"].append({**image, "name": TAIL_IMAGE + "_Right", "bufferView": picture})

    left_material = next(i for i, m in enumerate(model["materials"]) if m["name"] == TAIL_MATERIAL)
    material = copy.deepcopy(model["materials"][left_material])
    material["name"] = TAIL_MATERIAL + " right"
    colour = material["pbrMetallicRoughness"]["baseColorTexture"]
    model["textures"].append({**model["textures"][colour["index"]], "source": len(model["images"]) - 1})
    colour["index"] = len(model["textures"]) - 1
    model["materials"].append(material)

    moved = 0
    for mesh in model["meshes"]:
        for primitive in [p for p in mesh["primitives"] if p["material"] == left_material]:
            accessor = model["accessors"][primitive["indices"]]
            code = {5123: "H", 5125: "I"}[accessor["componentType"]]
            indices = [i for (i,) in read(primitive["indices"], code, 1)]
            positions = read(primitive["attributes"]["POSITION"], "f", 3)
            sides = {False: [], True: []}
            for i in range(0, len(indices), 3):
                triangle = indices[i : i + 3]
                a, b, c = (positions[k] for k in triangle)
                # The right wing is toward -Z, so a face seen from the right winds clockwise in the XY plane.
                area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
                sides[area < -1e-6] += triangle
            if not sides[True] or not sides[False]:
                sys.exit(f"error: {mesh['name']} does not have two sides")

            def add_indices(values):
                target = append(struct.pack(f"<{len(values)}{code}", *values), target=34963)
                model["accessors"].append(
                    {
                        "bufferView": target,
                        "componentType": accessor["componentType"],
                        "count": len(values),
                        "type": "SCALAR",
                    }
                )
                return len(model["accessors"]) - 1

            mesh["primitives"].append(
                {**primitive, "indices": add_indices(sides[True]), "material": len(model["materials"]) - 1}
            )
            primitive["indices"] = add_indices(sides[False])
            moved += len(sides[True]) // 3

    binary.extend(bytes(-len(binary) % 4))
    model["buffers"][0]["byteLength"] = len(binary)
    text = json.dumps(model, separators=(",", ":"), ensure_ascii=False).encode()
    text += b" " * (-len(text) % 4)
    result = struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary))
    result += struct.pack("<I4s", len(text), b"JSON") + text
    result += struct.pack("<I4s", len(binary), b"BIN\0") + binary
    with open(sys.argv[2], "wb") as file:
        file.write(result)
    print(f"Moved {moved} triangles to the right-hand picture. SHA-256 {hashlib.sha256(result).hexdigest()}")


if __name__ == "__main__":
    main()
