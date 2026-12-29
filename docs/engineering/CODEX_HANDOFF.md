# Handoff to Codex: flight dynamics and ground handling

Replace the free fall in `AircraftSimulation` with a real aircraft, behind the existing contract. Rendering, input and the
airfield already work and should need no changes.

## Start here

1. `AGENTS.md`, then `docs/specifications/SIMULATION_CONTRACTS.md`
2. `simulation/aircraft_simulation.cpp`, the step you will extend, and `tests/test_simulation.cpp`
3. `docs/migration/FLIGHT_MODEL_REFERENCE.md`: every equation, constant and aircraft parameter of the old model
4. `tests/fixtures/flight_reference_scenarios.json`: 22 scenarios with inputs and expected values

5. `docs/specifications/VALIDATION.md`: tolerances, and what the reference numbers do and do not prove
6. `docs/reference/KNOWN_DEFECTS.md` and `docs/reference/FLIGHT_PERFORMANCE.md`; `tools/reference/flight_port.py` is a runnable copy of the
   old equations

These are enough; no other repository is needed. The original source is public for the rare unclear point:
[`game/src/flight.rs`, `sim.rs`, `aircraft.rs`](https://github.com/TanmayDabhade/flightsim/tree/42b3ad228dd80cccdd7b221553d5266519fce96e/game/src).

```sh
git switch -c feat/<task>           # one branch for each step below
tools/dev test headless-debug       # no graphics libraries, no setup needed
tools/dev test headless-sanitize
```

## Paths

| | |
| --- | --- |
| Yours | `simulation/*.cpp` and new files there, `tests/test_simulation*.cpp`, `tests/fixtures/`, `assets/aircraft/*/aircraft.cfg` (physics keys) |
| Yours, additions only | source lists in `simulation/CMakeLists.txt` and `tests/CMakeLists.txt` |
| Agree first | existing headers in `simulation/`, `aircraft/aircraft_definition.*`, `docs/specifications/` |
| Not in this task | `engine/`, `game/`, `world/`, `shaders/`, `cmake/`, `CMakePresets.json`, `.github/` |

`AircraftConfiguration` has to grow (wing, drag, engine, flaps, gear). Do that first, as a pull request of its own that raises
`kContractVersion` to 2 and extends the parser and the specification. Decide in the same pull request:

| Question | Proposal |
| --- | --- |
| New `AircraftState` fields | flap angles in radians, load factor, angle of attack, sideslip; one owner for each value |
| Which limits are simulation and which are rules | the simulation reports contact speed, bank, pitch and gear; the game decides what is a crash |
| When `kLiftoff` is emitted | on the step in which the last wheel leaves the ground |
| Whether `on_ground` stays one flag | keep it, meaning any wheel in contact; add wheel states in step 5 |

**One change in `game/` is needed and is not yours.** `game/airfield_scene.cpp` passes a default `EnvironmentState{}` (sea level)
to every step. Provide a pure function in `simulation/`, for example
`EnvironmentState standard_atmosphere(double height_m)`, and the rendering side will call it. Throttle, flap, gear and brake
keys do not exist yet either; the contract fields do. Until then drive the simulation from tests.

## What to build, in order

Each step is a pull request that passes its own tests.

1. **Atmosphere:** ISA density, pressure, temperature and speed of sound to 20 km, as a function returning
   `EnvironmentState`.
2. **Aerodynamics:** lift with stall, flaps, drag with compressibility, side force.
3. **Engines:** jet with and without afterburner, piston with propeller; thrust and fuel flow; fuel in the mass.
4. **Rotation:** roll, pitch and yaw response, trim, load-factor and angle-of-attack limits.
5. **Ground:** wheels, braking, steering, rotation, liftoff, swept contact.
6. **Data** for F-16C, C172S, F/A-18C and DA40NG.

## Old functions

`flight.rs`, by line at commit `42b3ad2`:

| Topic | Functions |
| --- | --- |
| Atmosphere | `density` 121, `sigma` 127, `sound_speed` 132 |
| Lift and stall | `lift_coeff` 140, `flap_coeffs` 157, `stall_alpha` 163, `stall_speed` 170, `rotate_speed` 178 |
| Drag | `wave_drag` 187, `drag_coeff` 199 |
| Engine | `throttle_split` 209, `thrust` 215, `fuel_flow` 233 |
| Trim helpers | `throttle_for` 247, `alpha_for` 260, `trim_alpha` 443, `turn_comp` 456 |
| Systems | `snap_flaps` 270, `step_systems` 279 |
| Flight | `step_air` 339, `to_air` 481 |
| Ground | `to_ground` 493, `step_ground` 508 |

Also `sim.rs`: `surface` 174, `touchdown_fault` 186, `step` 228. Parameters for all four aircraft are in `aircraft.rs`.

## Differences in convention

| | Old | Here |
| --- | --- | --- |
| Yaw and roll rate | pilot signs, right positive | right-handed body axes, **left** positive. Convert with `pilot_rates()` |
| Gravity | 9.81 | 9.80665 (`kStandardGravityM_s2`) |
| Throttle input | rate of change | lever position |
| Sideslip and pitch/roll sticks | | same sense as here |
| Quaternion constructor | `glam` takes (x, y, z, w) | `glm` takes (w, x, y, z) |

To compare with the old values, run the scenarios with gravity 9.81; make it a test parameter, not a global.

## Known defects: do not port silently

Details, inputs and tests: `docs/reference/KNOWN_DEFECTS.md`. For each, either fix it and record the difference, or keep it with a comment and a test that names it.

| Id | Defect |
| --- | --- |
| N01 | Input was sampled and ramped per rendered frame, so handling depended on frame rate. Here the simulation does the ramps, but `game/application.cpp` still samples once per frame. Queuing input by step is a separate task in `game/` |
| N02 | Sensitivity above 1 commanded more than full deflection. `sanitized()` prevents it |
| N03 | Speed jumps by cos(pitch) when the aircraft leaves or meets the ground |
| N04 | `add_en` divides by cos(latitude) and fails at the poles |
| N05 | `throttle_for` returns NaN at zero speed |
| N06 | Lift can align with the flow at extreme attitudes |
| N08 | Contact is checked only at step ends; a fast descent can pass through the ground |
| P01, P02 | True and equivalent airspeed are mixed in limits and damping |
| P03 | Afterburner fuel flow is ambiguous: 4.539 or 6.914 kg/s for the F-16C depending on what the coefficient applies to |
| P04, P05 | One touchdown limit ignores combinations; brakes ignore the load on the wheels |
| P06 | Liftoff needs continued back stick |
| P08 | Some state survives a crash and restart |
| P09 | The F-16C's 25° angle-of-attack limit lies above its 22.3° stall, so the limiter does not protect it |
| | Drag falls after the stall; engines have no idle thrust or spool-up; gear speed limits exist in data but are unused |
| | Climb rate against published figures: DA40 48% high, C172 19% low; C172 takeoff roll 56% long |

## Acceptance criteria

- The 22 scenarios in `flight_reference_scenarios.json` run in CTest: startup, acceleration, takeoff, climb, cruise, turn, stall,
  supersonic, fuel, approach, landing, ground handling.
- **Port equivalence**, with the old constants and behaviour selected: 0.01 m, 0.001 m/s, 0.001°, 0.0001 kg, events within
  one step.
- **Deliberate differences** are listed in `docs/migration/MIGRATION_TRACKER.md` with the reason and the new value.
- Every step stays finite for any sanitized input, including zero airspeed, vertical flight, poles and an empty tank. Fuzz it
  with a fixed seed: at least 100,000 steps under the sanitizers.
- Energy: with no thrust, drag never increases the sum of kinetic and potential energy beyond integration error.
- Halving the step changes a 10 s manoeuvre by an amount you state and justify.
- A step takes under 10 µs in `headless-release`, and does not allocate.

**Reading the scenarios.** `controls` lists stick positions by time span, `throttle_rate` is the old rate input (0.6 per second at
full), and `controller` describes any closed loop used, such as holding a pitch angle. Compare with `derived_reference`:
checkpoints, events and the end state. The project has no JSON library and does not need one for this: turn the file into a
C++ table or a key-value file, and check the converted copy in beside it.

**About the reference numbers.** They come from an independent Python port, not from the Rust program, and use a flat Earth. In
ECEF there is an extra v²/R, 0.01 m/s² at 250 m/s. Where they and the Rust source disagree, the source wins; write down
what you found. Capturing real output from the Rust game would settle it, but needs the owner's permission.

## Numerical points

- Work relative to the air: subtract `wind_ecef_m_s` first. Angles from `atan2`, guarded at low speed.
- Get altitude from `geodetic_from_ecef`, once per step.
- The attitude update must use the exponential map, as now, and renormalize.
- Stiff parts (damping at high speed, gear struts) can be unstable at 60 Hz with explicit integration. Use substeps inside the
  step or an implicit form; do not change the step length.
- Test contact with the path between two steps, not the end point.
- The gear-extension clamp at the ends of travel reports a lock one step late or early because 1/180 is not exact. The
  existing test allows for it.

## Hand back

Use `HANDOFF_TEMPLATE.md`. Say which scenarios pass, which differ and why, and what was not tested.
