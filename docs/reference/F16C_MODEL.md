# F-16C model: moving parts

**Transcribed** from `viper.rs`, where the values were measured from the mesh. Model axes: nose -X, up +Y, left wing +Z; the aircraft
origin is at (0, 1.6, 0). All joints hang from `Root` at (0, 1.7, 0). Quaternions are (x, y, z, w).

## Control surfaces

Joints sit near the middle of their parts, so a part must turn about its hinge line, not about its joint. Left side shown; mirror Z for the right.

| Joint | Hinge from | to | Angle |
| --- | --- | --- | --- |
| `Stabilator_L/R` | (5.58, 1.76, 0.83) | (5.58, 1.73, 3.0) | elevator 0.38 rad, aileron 0.09 rad opposite |
| `Flaperon_L/R` | (3.04, 1.815, 1.68) | (3.04, 1.777, 4.43) | aileron 0.37 rad, plus the flap angle |
| `Leading_Flap_L/R` | (0.403, 1.820, 1.32) | (2.781, 1.771, 4.82) | 0.75 of the trailing-edge flap angle |
| `Rudder` | (5.79, 2.47, 0) | (6.91, 4.79, 0) | 0.52 rad |

All are in `aircraft.cfg` and tested; signs there follow Circuit's hinge direction. In Circuit the simulation gives the leading-edge angle itself,
so the factor 0.75 is not used.

## Landing gear

Joints rest with the gear down (identity). Slerp from identity to this rotation as the gear comes up; it is the last frame of the file's
`Gear_Retract` clip. Circuit reads the same rotations from `aircraft.cfg`.

| Joint | Rotation when up |
| --- | --- |
| `Gear_Nose` | (0, 0, 0.92427, 0.38173) |
| `Gear_Main_L` | (-0.16966, 0.26936, 0.52123, 0.79182) |
| `Gear_Main_R` | (0.16966, -0.26936, 0.52123, 0.79182) |
| `Wheel_Main_L` | (-0.43994, 0.17810, -0.55903, 0.67987) |
| `Wheel_Main_R` | (0.43994, -0.17810, -0.55903, 0.67987) |
| `Door_Nose`, `Door_Main_R` | -90° about X |
| `Door_Main_L` | +90° about X |

In the last pose a bar of each main leg still reaches below the fuselage and the main doors do not close the bays. Seen in a drawing of
the mesh in December 2026. The clip in the file does the same, so this needs a correction of the model, not of the code.

## Other

- Exhaust: the nozzle ends at (6.98, 1.8, 0). Flame cones of radius 0.42 and 0.27 m were added in code.
- Canopy: the file asks for transmission. The old game replaced it with tinted glass, colour (0.10, 0.12, 0.10), opacity 0.42, roughness 0.04.
- Navigation lights are materials named `Port navigation` and `Starboard navigation`, made emissive in code.
- Detail levels: LOD0 93,636 triangles, LOD1 42,145, LOD2 15,933, same skeleton. The old game went from LOD0 to LOD2 at 400 m, visibly.
  Circuit ships corrected levels: `docs/engineering/ASSET_PIPELINE.md`.
- How to get LOD1, LOD2, the collision boxes and the Blender file: `docs/engineering/ASSET_PIPELINE.md`.
