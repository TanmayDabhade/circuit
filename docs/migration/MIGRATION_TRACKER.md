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
| Input independent of frame rate | `input.rs` | Done | `game/step_input.*`; key changes are queued by step (N01) |
| Surface and gear travel | `flight.rs` `step_systems` | Done | Hook and speed brake too. Flaps and spool-up are not included |
| Atmosphere | `flight.rs` | Planned v0.0.3 | Codex |
| Lift, drag, stall, flaps | `flight.rs` | Planned v0.0.3 | Codex |
| Jet and piston engines, fuel | `flight.rs` | Planned v0.0.3 | Codex; resolve P03 |
| Trim, limiter, turn compensation | `flight.rs` | Planned v0.0.3 | Codex |
| Ground roll, steering, brakes | `flight.rs` `step_ground` | Planned v0.0.4 | Codex |
| Touchdown limits, crash, landing score | `sim.rs` `touchdown_fault`, `finish_landing` | Logic done | `game/flight_rules`, tested; the running application not yet looked at. Tail strike and drift are new (P04) |

## Aircraft

| Feature | Old source | Status | Here / target |
| --- | --- | --- | --- |
| F-16C model, LOD0 | `F16C/`, `viper.rs` | Done | `assets/aircraft/f16c` |
| F-16C stabilators, flaperons, rudder | `viper.rs` `joint` | Done | Hinges and angles in `aircraft.cfg`; directions tested |
| F-16C flaps and landing gear | `viper.rs` | Done | Gear, bays and doors rebuilt by `tools/refine_f16c.py`; looked at |
| F-16C speedbrakes, hook | `viper.rs` | Done | All jets; `docs/reference/SPEED_BRAKE_AND_HOOK.md`. Looked at |
| F-16C canopy | `viper.rs` | Planned v0.0.2 | Needs a field in the simulation contract |
| F-16C LOD1, LOD2 | `F16C/` | Done | `game/detail_level`. Switched by size on the screen instead of distance |
| F-16C performance data | `aircraft.rs` | Partial | Flight parameters, forces and rate response tested. Ground motion pending |
| F/A-18C, C172S, DA40NG data | `aircraft.rs` | Done | Physics-only profiles under `assets/aircraft` |
| F/A-18C, C172S, DA40NG models | `jet.rs`, `craft.rs` | Planned v0.1.0 | Were built from code; new models needed |

## World

| Feature | Old source | Status | Here / target |
| --- | --- | --- | --- |
| Runway and markings | `marks.rs`, `pavement.rs` | Done | `world/airfield`, one runway. Written anew |
| Flat ground and surface query | `terrain.rs`, `sim.rs` `surface` | Done | `FlatAirfieldSurface` |
| Sky, sun, haze | `sky.rs` | Done | `SkyModel`; time of day from `--time`, still during a flight; no moon or stars |
| Clouds | `clouds.rs` | Done | `engine/rendering/clouds`, `shaders/clouds.mat`; written anew, see decision 0009. They drift with the wind; overcast skies and rain: `game/cloud_cover`, `game/rain` |
| Wind and gusts | none | Written anew | `game/weather`: power law and Dryden gusts (MIL-F-8785C), into `EnvironmentState::wind_ecef_m_s` |
| Flames, mist, contrails, smoke | none | Written anew | `game/air_effects`, `game/effects_layer`; `docs/reference/AIR_EFFECTS.md`. Only seen; the flame lights nothing at night |
| Terrain | `terrain.rs` | Partial | Generated world only; see "Generated world" below |
| Moving render origin | `origin.rs` | Done | `RenderAnchor`; the frame moves after 200 m. Pictures before and after a move are compared, also 1,000 km away |
| Airports, taxiways | `airports.rs`, `taxi.rs`, `bases.rs` | Done | All 22, with pavement under the wheels, lights (`world/airport_lights`), taxi lines, signs (`world/airport_signs`) and buildings (`world/airport_buildings`) |
| Glide path, PAPI | `plan.rs` | Done | `world/approach_guidance`, drawn by `world/airport_lights`; shown on the head-up display by `game/cockpit_displays` |

## Application

| Feature | Old source | Status | Here / target |
| --- | --- | --- | --- |
| Window, fullscreen, settings | `main.rs`, `menu.rs` | Done | Settings are a text file that the menu changes |
| Frame pacing | `pacing.rs` | Done | |
| Inspection camera | `camera.rs` | Done | |
| Chase, cockpit, fly-by cameras | `camera.rs` | Partial | `game/flight_cameras.*`; tested without graphics, not yet looked at. A tower camera needs an airport |
| Cockpit, movable head | none | Written anew | `game/cockpit*`, `game/pilot_head`; `docs/reference/F16C_COCKPIT.md`. Switches move but have no systems behind them |
| Weapons and tanks | none | Written anew | `aircraft/stores.*`, `game/store_meshes.*`; `docs/reference/F16C_STORES.md`. They change mass, drag, fuel and limits. Nothing can be released |
| Head-up display, on-screen text | `hud.rs`, `canvas.rs`, `ui.rs` | Partial | `game/hud`: speed, height, heading, messages, frame times. Letters in `game/text_canvas`: our own lines on the displays, Barlow in menus and messages. Flight path and horizon symbols are in the cockpit |
| Map in flight, other players on it | (new) | Partial | `game/map_tablet`, key M: area chart, airfield diagrams, airfield data. Other players in the colours of their team |
| Menu | `menu.rs` | Done | `game/launch_screen` without a world, `game/menu` during a flight. Not usable with a gamepad |
| Head tracking with headphones | (new) | Built, not tried | `engine/platform/head_tracker`, `game/head_tracking`. macOS 14; nobody has worn it yet |
| Pilot record and grade | (new) | Done | `game/logbook`. What each grade and level takes is our own choice |
| Gamepad and joystick | `input.rs` | Partial | Tested with virtual devices; real ones not tried. The mapping is fixed |
| Voice radio | (new) | Built, not tried | `game/voice_*`, `game/radio_panel`, `engine/platform/voice_audio`; decision 0012. Tested as numbers and with SDL's dummy devices; nobody has spoken over it yet |
| Sound | `sound.rs` | Written anew | Decision 0008; tested as numbers, nobody has listened to it yet. Muffled as under a helmet in the cockpit view |
| Visor | (new) | Done | `game/visor`, key V; clear or tinted |
| Warnings, hints | `game.rs` | Logic done | `game/warnings`, `game/circuit_guide`; shown at the top of the screen. TRAFFIC waits for other aircraft |
| Tower, taxi routes | `game.rs`, `taxi.rs` | Logic done | `game/tower`, `world/taxi_route`; other aircraft are only simulated in tests, the green lights are not drawn |
| Flight bag, flight plan | `efb.rs`, `plan.rs` | Written anew | `game/route`, `game/navigator`: a destination chosen on the map, a route there by the traffic pattern or straight in. Shown on the map, the round map (`game/radar_circle`) and the cockpit displays. One cannot add points |
| Challenges and best times | `game.rs` | Planned after v0.1.0 | |
| Multiplayer | `net/` | Partial | `engine/net`, `game/multiplayer` (`docs/reference/MULTIPLAYER.md`), with teams and invitations. Left out: watching others after a crash, test pilots, a server without a window, collisions |
| Generated world and its 22 airfields | `theater/`, `bases.rs` | Partial | `TerrainFunction` gives heights within 1 cm of the reference, apart from our small hills; `TileSelection` and `build_tile` give the meshes, `TerrainSurface` the same ground to the wheels; `TerrainStreamer` loads them in the background; `Landscape` draws them with all runways, taxiways and aprons. `build_scenery` adds woods, hedges, farms and villages. Rock is missing, and nothing of the scenery can be hit |

## Deliberate differences

| Subject | Old | New | Reason |
| --- | --- | --- | --- |
| Gravity | 9.81 m/s² | 9.80665 m/s² | Standard value |
| Throttle input | rate | position | Matches hardware; independent of sampling |
| Rate signs | right positive | right-handed axes | One rule for all rotations |
| Player data folder | `Circuit` | `Circuit Simulator` | The old game's saves stay untouched |
| Small hills | Shapes 9 km wide, flat from low down | Up to 80 m more, about 2.5 km apart, none near airports or shores (`TerrainSample::hills_m`) | The land looked flat |
| N06 | Degenerate lift could do work | Lift is zero when projected up has length at most 1e-8 | No unique lift direction |
| P09 | F-16C limit 25° above clean stall | Production uses the lower of stall and configured limit | Reduce pitch demand before stall |
| P03 | Incremental wet TSFC | Retained, 4.539 kg/s at full burner, sea level | Owner selected incremental thrust |
| Exhaustion | Lost final tick of thrust | Proportional impulse on final tick | Use only available fuel |
| Level trim | Flat replay has no horizon transport | ECEF jet response includes local curvature and normal acceleration feedback | Hands-off trim |

## Flight implementation through D7

The original planning rows above describe the migration sequence. The dry atmosphere, aerodynamic forces,
engines, rate response and four aircraft profiles now run headlessly. The flat comparison passes the 22
derived scenarios using the old constants. See `tests/fixtures/README.md` for the exact boundary between
shared equations and the test adapter. The ground adapter exists only to reproduce historical events.
The game supplies standard air at the aircraft's height and keyboard levers (D8). Production wheels remain a separate task.

The three additional profiles use `load_aircraft_configuration`. They have no visual assets. Loading one
as a renderable aircraft is an error. Payload is selected before constructing the simulation. Fuel mass
then decreases during the flight. Stores of the F-16C add mass, drag and
fuel (`aircraft/stores`). The F-22A, the F-35A and the F-15E are new in Circuit and never were in the old simulator. The F/A-18C keeps its old flight data and got a new model, cockpit and stores. The calculations do not simulate weapon release, an uneven load or different fuel chemistry.

### Swept contact (G1)

The origin follows the ECEF segment between ticks. The sweep probes at most 0.75 m apart for paths up to
96 m per tick, then bisects the first detected crossing to 0.01 mm. On a height discontinuity the hit
uses the raised side. N08 tests cover a two-metre lip and 300 m/s descents on flat and inclined ground.
A point query cannot exclude narrower intervening features or detect wingtip collisions. Exact arbitrary
terrain sweeps would need access to terrain geometry or a conservative bound from the world.

### Strut forces (G2)

The suspension solver takes independent unloaded contact arms, spring and damping coefficients, mass and
pitch and roll inertia. Each wheel samples its own ground height. Backward Euler couples vertical,
pitch and roll speeds through nonnegative contact forces at 60 Hz. The tests use synthetic rigs and
static moment balance. The solver assumes small rotations in the runway frame.
Aircraft-specific rig data and snapshot integration await a shared contract. The historical aircraft
profiles have no strut stiffness, damping, mass-centre location or inertia data.

### Rolling contact (G3)

The tire solver takes post-suspension loads and predicts forward, lateral and right-handed yaw velocity.
Pedals steer the nose wheel. The two brake levers act independently on the mains. Each wheel shares
its friction circle between longitudinal and lateral forces. Cornering stiffness is normalized by load.
The low-speed slip model uses a 1 m/s denominator floor. P05 tests include zero load, unequal braking,
a near-stop and a 50 kt turn. Aircraft-specific grip and stiffness require calibration before integration.

### Coupled ECEF ground response

`resolve_ground_reaction` applies suspension and tire impulses after external forces and before pose
integration. It converts origin velocity to mass-centre velocity and back, including the rate cross
offset term. The reaction reports wheel loads, compression, tire forces and whether a wheel supports
the aircraft. A retracted or unloaded rig leaves the incoming motion unchanged.

The tests supply synthetic geometry at 1500 kg. No calibrated aircraft data is implied. The step still
uses its parked hold until the shared configuration and wheel snapshot contract is accepted. This helper
assumes small pitch and roll relative to the ground and a common surface normal at the mass centre.
