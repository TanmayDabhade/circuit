# Asset pipeline

Runtime files live in `assets/`, are copied by the build and verified by checksum at startup. Origins and licences are
listed in `assets/CREDITS.md`, which ships with the game. Everything needed to build, run and
test is in this repository. The editable Blender file and the original models are not; fetch them, checked by SHA-256, with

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
`model.gear_parts` names the joints of the landing gear, each with its `pivot_m` and its rotation when stowed. `model.bay_parts` names the doors of the weapon
bays, each with its `pivot_m` and its rotation when open. `tests/test_aircraft_and_world.cpp` checks that every edge moves the right way.

## The F-16C

| | |
| --- | --- |
| Source | [`F16C/F16C_Refined_LOD0.glb`](https://github.com/TanmayDabhade/flightsim/tree/42b3ad228dd80cccdd7b221553d5266519fce96e/F16C) of the Rust simulator, with its lettering corrected, without its simple cockpit and its stores, and with new gear, bays and tail |
| SHA-256, original | `7504b333216ae6b6db922ad2718a97842cfd46b8c1e4c419a5d251515f931c69` |
| SHA-256, shipped | `687c509a4c699e9e7d6a4d496f19787c4e02e6fcf35198ce4c5ec18a9e2ded11` |
| Size | 15.06 m long, 4.88 m high, 9.96 m clean span |
| Contents | 60,770 triangles, 22 meshes, 20 materials, 1 skin, 13 embedded PNGs, 3 animation clips |
| Axes | nose -X, +Y up, left wing +Z, wheels touch y = 0 |

Joints, gear poses and materials: `docs/reference/F16C_MODEL.md`. Not used yet: the collision proxies and the animation clips.

### Lettering

The original has three defects in its pictures. `tools/fix_f16c_lettering.py` derives the shipped file without them:

- One picture on both sides of the fin and rudder mirrors "SP 412" on the right. The right side gets a copy of the picture.
- The fuselage picture wraps around the body, so the lettering and the star on its right side are upside down.
- "NO STEP" is mirrored on top of the left wing and below the right one.

Only lettering and insignia are turned. Geometry, stripe, panel lines and paint are unchanged, and the original is only read.

```sh
cmake -P tools/fetch_aircraft_sources.cmake
python3 tools/fix_f16c_lettering.py .deps/aircraft-sources/F16C_Refined_LOD0.glb build/lod0.glb
python3 tools/open_f16c_cockpit.py build/lod0.glb build/open0.glb
python3 tools/refine_f16c.py build/open0.glb 0 build/refined0.glb
python3 tools/plain_f16c_glass.py build/refined0.glb build/clear0.glb
python3 tools/free_f16c_hook.py build/clear0.glb build/hook0.glb
python3 tools/trim_f16c_pylons.py build/hook0.glb assets/aircraft/f16c/f16c_lod0.glb
```

Another version of Python's zlib may pack the pictures differently and so change the checksum, but not the pictures. A test
compares the checksums in this document with the files. The other levels have the same pictures and go through the same tool.

### Cockpit

The original has a cockpit of 1,860 triangles: boxes for panels, consoles, stick, throttle and seat.
`tools/open_f16c_cockpit.py` leaves these pieces out of the most detailed level, and `game/cockpit_*.cpp` builds the cockpit
in code instead: `docs/reference/F16C_COCKPIT.md`. The other levels keep the boxes, which nobody sees from that far.

### Gear, bays and tail

In the original, black plates in front of a closed skin stood for the gear bays, doors and legs could not close or disappear, and tail,
ventral fins and pylons were boards with square edges. `tools/refine_f16c.py` replaces these parts in every level and leaves the
rest of the body, its pictures and its paint alone:

- The bays are cut out of the skin, and the piece that is cut out is the door. Closed, it cannot be told from the skin.
- Legs, braces and hinges are new. The main gear swings forward and the nose gear back, with its wheel turned flat. The tool prints the pivots and
  turns for `aircraft.cfg` and stops if a stowed part would come closer than 14 mm to a closed door.
- Stabilators, fin, rudder, ventral fins and pylons have a lens-shaped section, the speedbrakes a sharp rear edge.
- The air duct is raised over the nose bay, and the belly that hung into it is gone.
- Missiles, bombs, tanks and the targeting pod are left out, and their joints stay. The player chooses what to carry, so
  `game/store_meshes.cpp` builds it in code: `docs/reference/F16C_STORES.md`.

### Arresting hook

In the original the hook belongs to the hull. `tools/free_f16c_hook.py` moves its triangles to a node of their own, so that it can be lowered.

### Pylons

In the original the wing pylons began 0.4 m ahead of the leading edge and reached into the wing, so that their tops stood in front of it.
`tools/trim_f16c_pylons.py` moves their tops behind the hinge of the leading edge flap and slopes their fronts.

### Glass

The original canopy refracts. The renderer then draws the scene twice and reads past the edge of the first picture, which left a
ragged bright line along the top of the screen in the cockpit. `tools/plain_f16c_glass.py` keeps the tint and the reflections and drops the
refraction.

### Levels of detail

`game/detail_level` replaces `f16c_lod0.glb` by `f16c_lod1.glb` below 400 pixels of length on the screen and by `f16c_lod2.glb` below 150,
and goes back at 1.2 times that size. A drawing test checks that a switch changes the picture less than moving the aircraft
by half a pixel. Any model whose file name ends in `_lod0` needs both others beside it, with the same joints.

| File | Triangles | Widest picture | SHA-256 |
| --- | --- | --- | --- |
| `f16c_lod1.glb` | 31,733 | 1024 | `d7e96466d1087e692ab752d7b769b486cbc33b790e34752d3a75e1fff9d167e5` |
| `f16c_lod2.glb` | 16,082 | 512 | `b670a0ee3c85cd0d8ed2576cd403088d00ed55f46e9645431d36cfbe5ce012da` |

`tools/make_f16c_level.py` derives them from the originals, which had 42,145 and 15,933 triangles. In those, wings, tail and
pylons were shaded as if bent, visibly when the level changed, and the tailplane of LOD2 had the wrong paint. These parts
now come from LOD0. The pictures are smaller than the originals because at these sizes nothing finer can be seen.

```sh
for level in 1 2; do
  python3 tools/fix_f16c_lettering.py .deps/aircraft-sources/F16C_Refined_LOD$level.glb build/lod$level.glb
done
python3 tools/make_f16c_level.py build/lod1.glb build/lod0.glb 1024 build/open1.glb
python3 tools/make_f16c_level.py build/lod2.glb build/lod0.glb 512 build/open2.glb
for level in 1 2; do
  python3 tools/refine_f16c.py build/open$level.glb $level build/refined$level.glb
  python3 tools/plain_f16c_glass.py build/refined$level.glb build/clear$level.glb
  python3 tools/free_f16c_hook.py build/clear$level.glb build/hook$level.glb
  python3 tools/trim_f16c_pylons.py build/hook$level.glb assets/aircraft/f16c/f16c_lod$level.glb
done
```

## Aircraft made in code

`tools/make_f22a.py`, `tools/make_f18c.py`, `tools/make_f35a.py` and `tools/make_f15e.py` each write a whole aircraft: hull, wings, moving surfaces, gear, doors, glass and paint, at
three levels of detail. They need only Python's standard library, which is why the shape can be reviewed and changed like other code.
What several aircraft need, such as curves, wings, wheels, openings with doors, a palette of paints and the glTF writer, is in `tools/airframe.py`.

```sh
python3 tools/make_f22a.py assets/aircraft/f22a      # prints the moving parts for aircraft.cfg
python3 tools/make_f18c.py assets/aircraft/f18c
python3 tools/make_f35a.py assets/aircraft/f35a
python3 tools/make_f15e.py assets/aircraft/f15e
```

Dimensions and their sources: `docs/reference/F22A.md` and `F18C.md`.

| File | Triangles | SHA-256 |
| --- | --- | --- |
| `f22a_lod0.glb` | 20,926 | `2b3408d4aa53fc563942711e1153d17a6d568d6a1dc4f03876fa0d41fa2b174f` |
| `f22a_lod1.glb` | 9,101 | `c0ae37239bac68a0ee897cd344daa37225ac3a01c5f41bb24e82865431adb88e` |
| `f22a_lod2.glb` | 5,425 | `53b068a6fb8885b0b0f1e9e63404fc15b632875390ecbb766f4e1a068c32c72d` |
| `f18c_lod0.glb` | 25,656 | `9fe0e4d351ba4e5141c645d083b186d40f2b01506fea59ee3a4aa2fc81bd07e6` |
| `f18c_lod1.glb` | 10,685 | `98849b2adcdf94e4a896f78346a558225c3ac22f607892ba4a74e6841bc5d603` |
| `f18c_lod2.glb` | 5,969 | `ab09ef57dface5d00bf723d81746a552950fcc12e1b8b91da536a5468500b046` |
| `f35a_lod0.glb` | 20,986 | `4cc2fe49aab7153a1d46b9055d5af2d35efc1f37096e951ad702c5bb95fc9700` |
| `f35a_lod1.glb` | 9,239 | `c7a8cc0e4d79776a449460a5c432db6ba8447a430027b5929c320730cd461048` |
| `f35a_lod2.glb` | 5,020 | `fba92e87657fc8f7ed26861dd817dc0fc54600c68aa3ed00bb74e95cbaa37b1d` |
| `f15e_lod0.glb` | 25,260 | `f48f2037774156cc692f798544c44d5826acd7071d2c963bb628ab4e2a07ec50` |
| `f15e_lod1.glb` | 10,548 | `06989491723a577d793d30d0e8ec9e56b260ec94eef9e016a216758bd96fbd6b` |
| `f15e_lod2.glb` | 5,692 | `843db9807f4b343740c3cbd01fa6206c5475cfa442b99d36ca81a84990c287d8` |

## Materials

`shaders/*.mat` are Filament material sources for `apiLevel` 2. They receive ground positions in metres through UV0 and
build their patterns from them, so there is no texture to stretch. Shared GLSL goes in `shaders/*.glsl` and must be listed
as a dependency in `game/Application.cmake`.
