# Migration from the Rust simulator

Source: [`game/src`](https://github.com/TanmayDabhade/flightsim/tree/42b3ad228dd80cccdd7b221553d5266519fce96e/game/src) of the Rust simulator at commit `42b3ad2` (history; never changed). Status values: **Done**, **Partial**, **Planned**, **Not planned**.
"Done" means implemented here and covered by a test or looked at; it never means that code was translated line by line.

## Simulation

| Feature | Old source | Status | Here / target |
| --- | --- | --- | --- |
| WGS84 positions | `geo.rs` | Done | `simulation/geodesy`. Poles and date line tested |
| Local frames | `geo.rs` `ecef_to_local` | Done | `LocalFrame` |
| Offsets, distance, bearing | `geo.rs` `add_en`, `distance_m`, `bearing_deg` | Planned v0.0.6 | Needs a version without the pole failure (N04) |
| Fixed 60 Hz step, interpolation | `sim.rs`, `main.rs` | Done | `FixedStepScheduler`, `interpolated` |
| Control limits | `input.rs`, `sim.rs` | Done | `sanitized`; fixes N02 |
| Input independent of frame rate | `input.rs` | Partial | Ramps run in the step; sampling is still per frame (N01) |
| Surface and gear travel | `flight.rs` `step_systems` | Done | Flaps, hook and spool-up are not included |
| Atmosphere | `flight.rs` | Planned v0.0.3 | Codex |
| Lift, drag, stall, flaps | `flight.rs` | Planned v0.0.3 | Codex |
| Jet and piston engines, fuel | `flight.rs` | Planned v0.0.3 | Codex; resolve P03 |
| Trim, limiter, turn compensation | `flight.rs` | Planned v0.0.3 | Codex |
| Ground roll, steering, brakes | `flight.rs` `step_ground` | Planned v0.0.4 | Codex |
| Touchdown limits, crash | `sim.rs` `touchdown_fault` | Planned v0.0.4 | Rules move out of the simulation |

## Aircraft

| Feature | Old source | Status | Here / target |
| --- | --- | --- | --- |
| F-16C model, LOD0 | `F16C/`, `viper.rs` | Done | `assets/aircraft/f16c` |
| F-16C stabilators, flaperons, rudder | `viper.rs` `joint` | Done | Hinges and angles in `aircraft.cfg`; directions tested |
| F-16C leading-edge flaps, gear, canopy, speedbrakes | `viper.rs` | Planned v0.0.2 | |
| F-16C LOD1, LOD2 | `F16C/` | Planned v0.0.2 | |
| F-16C performance data | `aircraft.rs` | Partial | Flight parameters loaded by contract v2. Force and response models pending |
| F/A-18C, C172S, DA40NG data | `aircraft.rs` | Planned v0.0.3 | |
| F/A-18C, C172S, DA40NG models | `jet.rs`, `craft.rs` | Planned v0.1.0 | Were built from code; new models needed |

## World

| Feature | Old source | Status | Here / target |
| --- | --- | --- | --- |
| Runway and markings | `marks.rs`, `pavement.rs` | Done | `world/airfield`, one runway. Written anew |
| Flat ground and surface query | `terrain.rs`, `sim.rs` `surface` | Done | `FlatAirfieldSurface` |
| Sky, sun, haze | `sky.rs` | Done | `SkyModel`; fixed time of day |
| Clouds | `clouds.rs` | Planned after v0.1.0 | |
| Terrain | `terrain.rs` | Planned v0.0.5 | |
| Moving render origin | `origin.rs` | Partial | Camera-relative drawing exists; moving the frame comes with terrain |
| Airports, taxiways | `airports.rs`, `taxi.rs`, `bases.rs` | Planned v0.0.6 | |

## Application

| Feature | Old source | Status | Here / target |
| --- | --- | --- | --- |
| Window, fullscreen, settings | `main.rs`, `menu.rs` | Done | No menu; settings are a text file |
| Frame pacing | `pacing.rs` | Done | |
| Inspection camera | `camera.rs` | Done | |
| Chase, cockpit, tower cameras | `camera.rs` | Planned v0.0.2 | |
| Head-up display, on-screen text | `hud.rs`, `canvas.rs`, `ui.rs` | Planned v0.0.2 | |
| Menu | `menu.rs` | Planned v0.0.6 | |
| Gamepad and joystick | `input.rs` | Planned v0.0.3 | |
| Sound | `sound.rs` | Planned v0.0.6 | |
| Flight bag, flight plan | `efb.rs`, `plan.rs` | Planned after v0.1.0 | |
| Challenges and best times | `game.rs` | Planned after v0.1.0 | |
| Multiplayer | `net/` | Planned after v0.1.0 | Contracts already use ticks and copies |
| Generated world and its 22 airfields | `theater/`, `bases.rs` | Decision with v0.0.5 | Algorithm kept in `docs/reference/WORLD_GENERATION.md` |

## Deliberate differences

| Subject | Old | New | Reason |
| --- | --- | --- | --- |
| Gravity | 9.81 m/s² | 9.80665 m/s² | Standard value |
| Throttle input | rate | position | Matches hardware; independent of sampling |
| Rate signs | right positive | right-handed axes | One rule for all rotations |
| Player data folder | `Circuit` | `Circuit Simulator` | The old game's saves stay untouched |
