# Asset credits

| Asset | Origin | Licence |
| --- | --- | --- |
| `aircraft/f16c/f16c_lod0.glb`, `f16c_lod1.glb`, `f16c_lod2.glb` | Original geometry and textures made for the owner's earlier project with Blender 4.0.2 scripts (https://github.com/TanmayDabhade/flightsim, folder `F16C/source`). Derived from `F16C_Refined_LOD0.glb`, `LOD1` and `LOD2` by turning mirrored and upside-down markings round, and for the last two also by reducing pictures and repairing thin parts. | Owned by the project owner. All rights reserved: see `LICENSE`. US Air Force markings are representative and do not imply endorsement. |
| `aircraft/f22a/f22a_lod0.glb`, `f22a_lod1.glb`, `f22a_lod2.glb` | Geometry, paint and markings written for Circuit by `tools/make_f22a.py`. Dimensions were taken from published figures and measured on public three-view drawings; no other model or picture was used. | Owned by the project owner. All rights reserved: see `LICENSE`. US Air Force markings are representative and do not imply endorsement. |
| `aircraft/f18c/f18c_lod0.glb`, `f18c_lod1.glb`, `f18c_lod2.glb` | Geometry, paint and markings written for Circuit by `tools/make_f18c.py`. Dimensions were taken from published figures and measured on public three-view drawings; no other model or picture was used. | Owned by the project owner. All rights reserved: see `LICENSE`. US Navy markings are representative and do not imply endorsement. |
| `aircraft/f35a/f35a_lod0.glb`, `f35a_lod1.glb`, `f35a_lod2.glb` | Geometry, paint and markings written for Circuit by `tools/make_f35a.py`. Dimensions were taken from published figures and measured on public three-view drawings; no other model or picture was used. | Owned by the project owner. All rights reserved: see `LICENSE`. US Air Force markings are representative and do not imply endorsement. |
| `aircraft/f15e/f15e_lod0.glb`, `f15e_lod1.glb`, `f15e_lod2.glb` | Geometry, paint and markings written for Circuit by `tools/make_f15e.py`. Dimensions were taken from published figures and measured on the public domain three-view drawing in the US Army's FM 44-80; no other model or picture was used. | Owned by the project owner. All rights reserved: see `LICENSE`. US Air Force markings are representative and do not imply endorsement. |
| `textures/ground_color.jpg`, `textures/ground_normal.jpg` | ambientCG, "Ground037" | CC0 1.0 |
| `world/*.txt` | Maps and airfields of the owner's earlier project (https://github.com/TanmayDabhade/flightsim, commit `42b3ad2`). All places are fictional. | Owned by the project owner, as above |
| `sky/stars.txt` | Places, brightness and colours of stars from d3-celestial (https://github.com/ofrohn/d3-celestial), `data/stars.6.json`, shortened by `tools/make_stars.py` | Copyright 2015 Olaf Frohn. BSD 3-Clause: `licenses/D3_CELESTIAL.txt` |
| Letters of the menus, in `game/typeface_data.cpp` | Outlines of Barlow Semi Condensed 500 and 600 (https://github.com/jpt/barlow), package `@fontsource/barlow-semi-condensed` 6.0.3, converted by `tools/make_typeface.py` | Copyright 2017 The Barlow Project Authors. SIL Open Font License 1.1: `licenses/BARLOW.txt` |

The runway, its markings, the sky and the pavement and paint materials come from Circuit's own code. So do the
letters on the displays of the cockpits, which were drawn for Circuit as lines, and the symbols of the menus.

## Flight and tower voices

Original short game phrases synthesized offline using Carnegie Mellon University's
[Flite](https://github.com/festvox/flite) via FFmpeg, with the CMU US SLT and RMS voices.
See `tools/make_callouts.py` for text and processing. Only rendered speech ships with the game.
The files in `assets/audio` contain mono 16 kHz signed little-endian 16-bit PCM.
