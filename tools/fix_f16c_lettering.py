#!/usr/bin/env python3
"""Derives the F-16C models in assets/aircraft/f16c from the originals, with every marking the right way round.

usage: python3 tools/fix_f16c_lettering.py F16C_Refined_LOD0.glb OUTPUT.glb      (LOD1 and LOD2 likewise)

Tail: the original maps one picture onto both sides of the fin and rudder, so its lettering is mirrored on the right.
This gives the right side its own copy of that picture with only the lettering turned round.
Fuselage: one picture wraps around the body, so whatever is painted on its right side stands on its head. This turns the
lettering and the national insignia there. The rescue arrow keeps pointing at the canopy.
Wings: "NO STEP" is mirrored on top of the left wing and below the right one. Each surface has a quarter of the picture
to itself, so this mirrors the words there once more.
Panel lines and paint stay where they are, and no geometry changes. The original file is only read. Needs nothing beyond
Python 3 and takes some ten seconds.
"""

import copy
import hashlib
import json
import struct
import sys
import zlib

ORIGINAL_SHA256 = {
    "7504b333216ae6b6db922ad2718a97842cfd46b8c1e4c419a5d251515f931c69": "LOD0",
    "504d238266fc3a70b17b6d70580abac9ea0637b86a59c195b0b91b95e89390bd": "LOD1",
    "a54fa2c43bdaca964adcf68f1e97ed38ac8e57368c8e1295285b930d1faefc52": "LOD2",
}
TAIL_MATERIAL = "Tail \u2022 USAF markings"
TAIL_IMAGE = "Tail_BaseColor"
LETTERING_RGB = (51, 63, 76)
HINGE_RGB = (76, 88, 99)
HINGE_LINE = ((859, 40), (612, 984))
# Groups that are turned round as a unit, in pixels: left, top, right, bottom. "AF 91" then comes before "412" on both sides.
LETTERING_BOXES = ((560, 390, 762, 520), (550, 655, 805, 775))

FUSELAGE_IMAGE = "Fuselage_BaseColor"
# Sizes, places and colours as F16C/source/make_textures.py of the original drew them. The lower half of the picture is
# the right side of the aircraft, with the top of the fuselage at the lower edge.
PANEL_LINE_RGB = (79, 89, 99)
PANEL_LINE_COLUMNS = (642, 871, 1207, 1693, 2069, 2493, 2979, 3465, 3811, 4021)
PANEL_COLUMNS = (1442, 1991, 2446, 2979, 3512)
PANEL_ROWS = (1120, 1390)
PANEL_SIZE = (160, 95)
INSIGNIA = (3183, 1510, 43)  # Centre and radius.
INSIGNIA_RGB = ((55, 63, 71), (130, 140, 149))
# Left, top, right, bottom of the lettering, its colour, and what it is turned about: its own middle if None.
STENCILS = [
    ((800, 1516, 871, 1538), (71, 80, 88), None),  # RESCUE
    ((792, 1608, 873, 1640), (62, 71, 82), None),  # 0412
    ((1047, 1588, 1164, 1648), (77, 85, 93), None),  # WARNING and what follows
] + [
    ((x + 13, y + 16, x + 122, y + 46), (78, 86, 94), (x + PANEL_SIZE[0] / 2, y + PANEL_SIZE[1] / 2))
    for x in PANEL_COLUMNS
    for y in PANEL_ROWS
]

WINGS_IMAGE = "Wings_BaseColor"
WING_WORDS = (4, 10, 42, 22)  # Within a panel.
WING_PANEL_WIDTH = 65
WING_READABLE = ((389, 1638), (101, 113, 124))  # Below the left wing: a panel's corner, and the colour of its words.
WING_MIRRORED = [((x, y), (65, 77, 90)) for x, y in ((389, 614), (614, 399), (819, 204))] + [
    ((x, y), (101, 113, 124)) for x, y in ((1413, 1638), (1638, 1423), (1843, 1228))
]


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if pa <= pb and pa <= pc else b if pb <= pc else c


def read_png(data):
    """Returns width, height and rows of RGB bytes. Handles the 8-bit, non-interlaced RGB files in this model."""
    width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", data[16:29])
    if (depth, colour, interlace) != (8, 2, 0):
        sys.exit("error: a texture is not a plain 8-bit RGB PNG")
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


def paint_beside(rows, box, x, y):
    """The paint under the lettering. It changes slowly, so it lies between what is left and right of the box."""
    left, _, right, _ = box
    t = (x - left + 1) / (right - left + 2)
    return [p + (q - p) * t for p, q in zip(rows[y][3 * (left - 1) : 3 * left], rows[y][3 * right + 3 : 3 * right + 6])]


def find_lettering(rows, box, colour, line_columns=()):
    """Returns how much of each pixel the lettering covers, and the paint under it."""
    left, top, right, bottom = box
    coverage, paint = {}, {}
    for y in range(top, bottom):
        for x in range(left, right):
            under = PANEL_LINE_RGB if x in line_columns else paint_beside(rows, box, x, y)
            seen = rows[y][3 * x : 3 * x + 3]
            alpha = sum(u - s for u, s in zip(under, seen)) / sum(u - c for u, c in zip(under, colour))
            # Less than this is the paint's own unevenness, or on a line too close in colour to tell apart.
            if alpha > (0.5 if x in line_columns else 0.06):
                coverage[(x, y)] = min(alpha, 1.0)
                paint[(x, y)] = under
    if not 100 < len(coverage) < (right - left) * (bottom - top) * 0.7 or max(coverage.values()) < 0.8:
        sys.exit(f"error: no lettering in {box}")
    return coverage, paint


def move_lettering(rows, coverage, paint, colour, target):
    for x, y in coverage:
        rows[y][3 * x : 3 * x + 3] = bytes(round(u) for u in paint[(x, y)])
    for place, alpha in coverage.items():
        x, y = target(*place)
        under = rows[y][3 * x : 3 * x + 3]
        rows[y][3 * x : 3 * x + 3] = bytes(round(u + (c - u) * alpha) for u, c in zip(under, colour))


def turn_stencil(rows, box, colour, centre):
    left, top, right, bottom = box
    cx, cy = centre or ((left + right - 1) / 2, (top + bottom - 1) / 2)
    coverage, paint = find_lettering(rows, box, colour, PANEL_LINE_COLUMNS)
    move_lettering(rows, coverage, paint, colour, lambda x, y: (round(2 * cx - x), round(2 * cy - y)))


def mirror_wing_words(rows):
    # On the dark upper side the words hardly differ from the paint. They have the same shape everywhere, so take it
    # from where it is clear.
    def words_at(corner):
        return tuple(edge + corner[i % 2] for i, edge in enumerate(WING_WORDS))

    (from_x, from_y), clear_colour = WING_READABLE
    shape, _ = find_lettering(rows, words_at((from_x, from_y)), clear_colour)
    for (left, top), colour in WING_MIRRORED:
        coverage = {(x - from_x + left, y - from_y + top): alpha for (x, y), alpha in shape.items()}
        paint = {(x, y): paint_beside(rows, words_at((left, top)), x, y) for x, y in coverage}
        for (x, y), alpha in coverage.items():
            wanted = [u + (c - u) * alpha for u, c in zip(paint[(x, y)], colour)]
            if max(abs(w - s) for w, s in zip(wanted, rows[y][3 * x : 3 * x + 3])) > 6:
                sys.exit(f"error: no words in the wing panel at {left}, {top}")
        middle = 2 * left + WING_PANEL_WIDTH
        move_lettering(rows, coverage, paint, colour, lambda x, y, middle=middle: (middle - x, y))


def turn_insignia(rows):
    """Its bars and disc look the same either way up, so this turns only what is inside the disc."""
    cx, cy, radius = INSIGNIA
    reach = range(-radius, radius + 1)
    disc = [(x, y) for y in reach for x in reach if x * x + y * y < (radius - 1) ** 2]
    before = {(x, y): bytes(rows[cy + y][3 * (cx + x) : 3 * (cx + x) + 3]) for x, y in disc}
    if set(before.values()) != {bytes(colour) for colour in INSIGNIA_RGB}:
        sys.exit("error: no insignia where it was expected")
    for x, y in disc:
        rows[cy + y][3 * (cx + x) : 3 * (cx + x) + 3] = before[(-x, -y)]


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as file:
        data = file.read()
    level = ORIGINAL_SHA256.get(hashlib.sha256(data).hexdigest())
    if level is None:
        sys.exit("error: this is not an original F16C_Refined_LOD0, LOD1 or LOD2")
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

    def read_image(name):
        image = next(i for i in model["images"] if i["name"] == name)
        view = model["bufferViews"][image["bufferView"]]
        at = view["byteOffset"]
        return image, *read_png(bytes(binary[at : at + view["byteLength"]]))

    image, width, height, rows = read_image(FUSELAGE_IMAGE)
    for box, colour, centre in STENCILS:
        turn_stencil(rows, box, colour, centre)
    turn_insignia(rows)
    image["bufferView"] = append(write_png(width, height, rows))

    image, width, height, rows = read_image(WINGS_IMAGE)
    mirror_wing_words(rows)
    image["bufferView"] = append(write_png(width, height, rows))

    image, width, height, rows = read_image(TAIL_IMAGE)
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

    # Leave out what nothing refers to any more.
    used = sorted({a["bufferView"] for a in model["accessors"]} | {i["bufferView"] for i in model["images"]})
    packed = bytearray()
    for view in (model["bufferViews"][i] for i in used):
        body = binary[view.get("byteOffset", 0) : view.get("byteOffset", 0) + view["byteLength"]]
        view["byteOffset"] = len(packed)
        packed += body + bytes(-len(body) % 4)
    model["bufferViews"] = [model["bufferViews"][i] for i in used]
    for user in model["accessors"] + model["images"]:
        user["bufferView"] = used.index(user["bufferView"])
    binary = packed
    model["buffers"][0]["byteLength"] = len(binary)
    text = json.dumps(model, separators=(",", ":"), ensure_ascii=False).encode()
    text += b" " * (-len(text) % 4)
    result = struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary))
    result += struct.pack("<I4s", len(text), b"JSON") + text
    result += struct.pack("<I4s", len(binary), b"BIN\0") + binary
    with open(sys.argv[2], "wb") as file:
        file.write(result)
    print(f"{level}: moved {moved} triangles to the right-hand picture. SHA-256 {hashlib.sha256(result).hexdigest()}")


if __name__ == "__main__":
    main()
