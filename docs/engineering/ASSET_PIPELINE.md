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
| SHA-256, shipped | `3b842451a748d2d24769b05f190cef6763532226956c753674eb42023fd9cef5` |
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
python3 tools/free_f16c_hook.py build/clear0.glb assets/aircraft/f16c/f16c_lod0.glb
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
| `f16c_lod1.glb` | 31,733 | 1024 | `93c5e7dfaafff20275ba8af40d7f69984fa4bfe118f3e409d0f12529fa6dfd2b` |
| `f16c_lod2.glb` | 16,082 | 512 | `739e00efd849d0897d1c99098ababc9a52d1631472258f976a17211b4f719f77` |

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
  python3 tools/free_f16c_hook.py build/clear$level.glb assets/aircraft/f16c/f16c_lod$level.glb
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
| `f22a_lod0.glb` | 17,965 | `77fe831bb6895449d7cb1e0dfda84c2383e2a24d830d37e2a8cd719c656e294f` |
| `f22a_lod1.glb` | 8,057 | `5b5f8add0d63e04d176489f806ae2fe12e36a4495bafc9a95c4794b6d94bd312` |
| `f22a_lod2.glb` | 5,213 | `2305aa33544b594602f8c60d74ce8a8d08f922fa1d2627284f8978f4eefec129` |
| `f18c_lod0.glb` | 22,117 | `f019c0cc1e14572dabe2a35e918f791200dd36c106f0ea278b1da8be4c45d8d9` |
| `f18c_lod1.glb` | 9,023 | `295c6de9c40ad3804e88d496f9517b79bd9e271a7fc80c8232542c905e0225ca` |
| `f18c_lod2.glb` | 5,161 | `36dccb656de61687098c06a5390361170847e33230abfbe76b2600e2edae312f` |
| `f35a_lod0.glb` | 17,556 | `51f96ce16283be149d17bd76fd6098249519d4c2f4e662891cb533ff73fd4fcf` |
| `f35a_lod1.glb` | 7,586 | `1e90a673ffa454023d743abeda8300f6190aa46ee313eeff9ceaec9ed4f530e8` |
| `f35a_lod2.glb` | 4,558 | `ed721f0b549e0d14b123fe4826725dd14049fa0caf3804013d88038a7a64b94f` |
| `f15e_lod0.glb` | 21,414 | `17ed95b7fd7ecc2f21854f968f69e1912257a53ed4c929f3813d34b77de3c61f` |
| `f15e_lod1.glb` | 8,792 | `99d92598770417b9de56452395cdaa00b5613559e360791b44ae24039805f1d7` |
| `f15e_lod2.glb` | 4,960 | `8c72c87191b51a42865dac6a001466fc0265f56867b426901f13d7853944f004` |

## Materials

`shaders/*.mat` are Filament material sources for `apiLevel` 2. They receive ground positions in metres through UV0 and
build their patterns from them, so there is no texture to stretch. Shared GLSL goes in `shaders/*.glsl` and must be listed
as a dependency in `game/Application.cmake`.
