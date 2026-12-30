# Asset pipeline

Runtime files live in `assets/`, are copied by the build and verified by checksum at startup. Origins and licences are
listed in `assets/CREDITS.md`, which ships with the game. Everything needed to build, run and
test is in this repository. The editable Blender file and the unused detail levels are not; fetch them, checked by SHA-256, with

```sh
cmake -P tools/fetch_aircraft_sources.cmake      # into .deps/aircraft-sources
```

## Adding a file

1. Confirm where it comes from and that its licence allows redistribution. Add the row to `assets/CREDITS.md` first.
2. Put it under `assets/<kind>/`. Extensions copied today: `.cfg .glb .jpg .md .txt`; a new one must be added in both
   `game/Application.cmake` and `cmake/StageResources.cmake`.
3. Build. The file appears in `manifest.txt` automatically.

## Models

- Binary glTF (`.glb`), self-contained, metres, +Y up. References to other files are refused.
- Moving parts are named nodes or joints. A name in `aircraft.cfg` that the model lacks is an error at load.
- Loaded with Filament's gltfio and its prebuilt "ubershader" materials: metallic-roughness PBR, normal maps, clear coat,
  transmission.
- Textures inside the model are PNG or JPEG. Texture compression (KTX2/Basis) is worth adding when memory becomes a
  problem; it is not one yet.

## Aircraft

`assets/aircraft/<id>/aircraft.cfg` holds everything about one type. Units are part of the key names, unknown keys are
errors, and nothing has a silent default.

`model.nose_azimuth_deg` says which way the nose points in the file: 0 for -Z, 90 for +X, -90 for -X.
`model.origin_m` is the model point that coincides with the aircraft origin.
A control surface has a hinge line from `hinge_a_m` to `hinge_b_m` in model coordinates and an angle for full deflection of
each control, right-handed about that line. `trailing_flap` and `leading_flap` are its angle for each degree of flap.
`model.gear_parts` names the joints of the landing gear, each with its `pivot_m` and its rotation when stowed. `tests/test_aircraft_and_world.cpp` checks that every edge moves the right way.

## The F-16C

| | |
| --- | --- |
| Source | [`F16C/F16C_Refined_LOD0.glb`](https://github.com/TanmayDabhade/flightsim/tree/42b3ad228dd80cccdd7b221553d5266519fce96e/F16C) of the Rust simulator, with its lettering corrected |
| SHA-256, original | `7504b333216ae6b6db922ad2718a97842cfd46b8c1e4c419a5d251515f931c69` |
| SHA-256, shipped | `06cc6f8a01572b61544ffeedf30036370e170e486204dff8f3f1124aacc882ac` |
| Size | 15.06 m long, 4.88 m high, 9.96 m clean span |
| Contents | 93,636 triangles, 32 meshes, 20 materials, 1 skin, 13 embedded PNGs, 4 animation clips |
| Axes | nose -X, +Y up, left wing +Z, wheels touch y = 0 |

Joints, gear poses and materials: `docs/reference/F16C_MODEL.md`. Not used yet: LOD1 (42,145 triangles), LOD2 (15,933), the collision proxies and the animation clips.

### Lettering

The original has three defects in its pictures. `tools/fix_f16c_lettering.py` derives the shipped file without them:

- One picture on both sides of the fin and rudder mirrors "SP 412" on the right. The right side gets a copy of the picture.
- The fuselage picture wraps around the body, so the lettering and the star on its right side are upside down.
- "NO STEP" is mirrored on top of the left wing and below the right one.

Only lettering and insignia are turned. Geometry, stripe, panel lines and paint are unchanged, and the original is only read.

```sh
cmake -P tools/fetch_aircraft_sources.cmake
python3 tools/fix_f16c_lettering.py .deps/aircraft-sources/F16C_Refined_LOD0.glb assets/aircraft/f16c/f16c_lod0.glb
```

Another version of Python's zlib may pack the pictures differently and so change the checksum, but not the pictures. A test
compares the checksum above with the file. LOD1 and LOD2 have the same pictures, and the tool accepts them too.

The words on the underside of tanks and missiles read from the left of the aircraft on both sides. They share one small picture,
and seen from below neither way is up.

## Materials

`shaders/*.mat` are Filament material sources for `apiLevel` 2. They receive ground positions in metres through UV0 and
build their patterns from them, so there is no texture to stretch. Shared GLSL goes in `shaders/*.glsl` and must be listed
as a dependency in `game/Application.cmake`.
