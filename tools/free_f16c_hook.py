#!/usr/bin/env python3
"""Makes the arresting hook of an F-16C model a part of its own, so that it can be lowered.

    python3 tools/free_f16c_hook.py IN.glb OUT.glb

In the original, bar and claw belong to the hull. Their triangles go to a new mesh under a node called "Hook"; no vertex is
changed.
"""

import json
import struct
import sys

LOW, HIGH = (4.5, 0.9, -0.1), (6.75, 1.15, 0.1)  # Metres in the model: nose to -X, up +Y. Only the hook is inside.


def main():
    source, target = sys.argv[1:]
    with open(source, "rb") as file:
        data = file.read()
    length = struct.unpack_from("<I", data, 12)[0]
    model = json.loads(data[20 : 20 + length])
    body = bytearray(data[28 + length :])

    def values(index):
        entry = model["accessors"][index]
        view = model["bufferViews"][entry["bufferView"]]
        code, size = {5126: ("f", 4), 5123: ("H", 2), 5125: ("I", 4)}[entry["componentType"]]
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[entry["type"]]
        start = view.get("byteOffset", 0) + entry.get("byteOffset", 0)
        step = view.get("byteStride", size * width)
        return [struct.unpack_from(f"<{width}{code}", body, start + i * step) for i in range(entry["count"])]

    def indices(primitive, triangles):
        body.extend(bytes(-len(body) % 4))
        model["bufferViews"].append({"buffer": 0, "byteOffset": len(body), "byteLength": 12 * len(triangles), "target": 34963})
        for triangle in triangles:
            body.extend(struct.pack("<3I", *triangle))
        entry = {"bufferView": len(model["bufferViews"]) - 1, "componentType": 5125, "count": 3 * len(triangles), "type": "SCALAR"}
        model["accessors"].append(entry)
        return {**primitive, "indices": len(model["accessors"]) - 1}

    hull = next(node for node in model["nodes"] if "mesh" in node and node["name"].startswith("F16C_Root"))
    hook = []
    for place, primitive in enumerate(model["meshes"][hull["mesh"]]["primitives"]):
        points = values(primitive["attributes"]["POSITION"])
        inside = [all(a <= v <= b for a, v, b in zip(LOW, p, HIGH)) for p in points]
        flat = [i for i, in values(primitive["indices"])]
        triangles = list(zip(flat[::3], flat[1::3], flat[2::3]))
        taken = [t for t in triangles if all(inside[i] for i in t)]
        if taken and len(taken) < len(triangles):
            attributes = {k: v for k, v in primitive["attributes"].items() if k not in ("JOINTS_0", "WEIGHTS_0")}
            hook.append(indices({**primitive, "attributes": attributes}, taken))
            kept = [t for t in triangles if not all(inside[i] for i in t)]
            model["meshes"][hull["mesh"]]["primitives"][place] = indices(primitive, kept)
    count = sum(model["accessors"][p["indices"]]["count"] // 3 for p in hook)
    if not count:
        sys.exit(f"{source} has no hook in its hull")
    model["meshes"].append({"name": "Hook", "primitives": hook})
    model["nodes"].append({"name": "Hook", "mesh": len(model["meshes"]) - 1})
    parent = next(node for node in model["nodes"] if model["nodes"].index(hull) in node.get("children", []))
    parent["children"].append(len(model["nodes"]) - 1)
    print(f"{count} triangles in the hook")

    body.extend(bytes(-len(body) % 4))
    model["buffers"][0]["byteLength"] = len(body)
    text = json.dumps(model, separators=(",", ":"), ensure_ascii=False).encode()
    text += b" " * (-len(text) % 4)
    with open(target, "wb") as file:
        file.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(body)))
        file.write(struct.pack("<I4s", len(text), b"JSON") + text)
        file.write(struct.pack("<I4s", len(body), b"BIN\0") + body)


if __name__ == "__main__":
    main()
