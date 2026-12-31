#!/usr/bin/env python3
"""Makes the canopy of an F-16C model plain see-through glass.

    python3 tools/plain_f16c_glass.py IN.glb OUT.glb

The original asks for refraction (KHR_materials_transmission). The renderer then draws the scene twice, bends the
second picture through the glass, and reads past its edge: seen from the cockpit, a ragged bright line ran along the
top of the screen. A canopy a finger thick hardly bends anything, so its tint and reflections are enough.
Only the material changes; everything else is copied byte for byte.
"""

import json
import struct
import sys

GLASS = "Canopy tinted glass"
OPACITY = 0.22  # Of the tint. By eye, from inside and outside; the reflections come on top.


def main():
    source, target = sys.argv[1:]
    with open(source, "rb") as file:
        data = file.read()
    length, kind = struct.unpack_from("<I4s", data, 12)
    if data[:4] != b"glTF" or kind != b"JSON":
        sys.exit(f"{source} is not a binary glTF file")
    model = json.loads(data[20 : 20 + length])
    glass = [material for material in model["materials"] if material["name"] == GLASS]
    if len(glass) != 1 or "KHR_materials_transmission" not in glass[0].get("extensions", {}):
        sys.exit(f"{source} has no '{GLASS}' that refracts")
    del glass[0]["extensions"]
    glass[0]["pbrMetallicRoughness"]["baseColorFactor"][3] = OPACITY
    glass[0]["pbrMetallicRoughness"]["metallicFactor"] = 0.0
    used = json.dumps(model["materials"])
    kept = [name for name in model["extensionsUsed"] if name in used]
    if kept:
        model["extensionsUsed"] = kept
    else:
        del model["extensionsUsed"]
    text = json.dumps(model, separators=(",", ":"), ensure_ascii=False).encode()
    text += b" " * (-len(text) % 4)
    rest = data[20 + length :]
    with open(target, "wb") as file:
        file.write(struct.pack("<4sII", b"glTF", 2, 20 + len(text) + len(rest)))
        file.write(struct.pack("<I4s", len(text), b"JSON") + text + rest)


if __name__ == "__main__":
    main()
