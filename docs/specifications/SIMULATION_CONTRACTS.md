# Simulation contracts, version 8

The headers in `simulation/` are the contract; this page explains how they fit together. `kContractVersion` in
`contract_version.h` increases when a field, sign, unit, range or ordering changes meaning.

## Types

| Type | Owner | Meaning |
| --- | --- | --- |
| `AircraftConfiguration` | copied into the simulation | Fixed data for one type, from `aircraft.cfg` |
| `AircraftControls` | caller, by value each step | Positions of stick, pedals and levers. Not rates |
| `EnvironmentState` | caller, by value each step | Air at the aircraft: density, pressure, temperature, speed of sound, wind |
| `SurfaceQuery` | the world; borrowed during a step | Ground height, normal and kind under a point |
| `AircraftState` | the simulation | Position, velocity, attitude, rates, fuel, actuators |
| `SimulationSnapshot` | copied to whoever asks | The last two states and the clock |
| `SimulationEvent` | buffer in the simulation, valid until the next step | What happened, in physical terms |
| `SimulationClock` | the simulation | Completed steps. `seconds()` divides by 60 |

## Frames

| Frame | Origin | +X | +Y | +Z |
| --- | --- | --- | --- | --- |
| ECEF | Earth's centre | 0°N 0°E | 0°N 90°E | north pole |
| Local | any anchor point | east | up (ellipsoid normal) | south |
| Body | aircraft origin | right wing | canopy | tail |

Height is above the WGS84 ellipsoid, which also serves as mean sea level.

## Attitude and rates

`ecef_from_body` is a unit quaternion that takes body vectors to ECEF. `local_from_body(heading, pitch, bank)` builds the local
form; heading is clockwise from true north, pitch nose up, bank right wing down.

Angular velocity is in body axes, right-handed, relative to the Earth.

| Component | Positive means | `pilot_rates()` |
| --- | --- | --- |
| x | nose up | `pitch_rad_s = x` |
| y | nose **left** | `yaw_rad_s = -y` |
| z | **left** wing down | `roll_rad_s = -z` |

## Controls

| Field | Range | Positive |
| --- | --- | --- |
| `pitch` | [-1, 1] | stick back, nose up |
| `roll` | [-1, 1] | stick right |
| `yaw` | [-1, 1] | right pedal |
| `throttle` | [0, 1] | more power |
| `brake_left`, `brake_right` | [0, 1] | more braking |
| `flap_setting` | 0 and up | more flap |
| `gear_down` | | handle down |
| `speed_brake` | | open |
| `hook_down` | | arresting hook down |
| `engine_on` | | the engine starts and runs; the default |

`sanitized()` clamps every field and turns NaN and infinity into neutral. The simulation applies it itself.

## A step

`step(controls, environment, surface)` advances exactly 1/60 s, in this order:

1. sanitize controls
2. move actuators towards them at their travel rates
3. sum accelerations from the state at the start of the step
4. integrate velocity, then position and attitude with the **new** velocity; renormalize the quaternion
5. resolve ground contact
6. advance the clock

Events are recorded in that order and carry the new tick. The buffer holds 16; more are counted in `overflowed()`.

**Guarantees.** A step does not allocate, lock, log, read a clock or call anything outside its arguments. The same inputs give the
same bits on the same build. Across compilers or processors expect agreement to a tolerance, not to the bit.

**Threads.** One thread owns an `AircraftSimulation`. Others receive snapshots by value.

## Current step behaviour

Configured wings use air-relative lift, drag and side force, thrust with fuel burn, and commanded body rates.
The atmosphere is supplied by the caller. Gravity acts along the ellipsoid normal. A zero-area test body
retains analytical free fall. Aircraft without a deployed wheel rig retain the body contact stop.
With gear down, sweep unloaded tire paths to the earliest hit. Apply wheel reactions during the
remaining time and on subsequent supported ticks. The suspension controls roll and reacts to pitch on the
runway. Back stick commands rotation above 85% of the estimated rotation speed. The estimate
uses forward airspeed, current mass, air density, flap lift and the configured pitch limit.
On the runway fin and rudder turn the aircraft as in the air, weighted with the dynamic pressure, so that it stays straight at
speed. Full brake uses 90% of a wheel's grip, like an anti-skid system; the rest holds it sideways. That share is estimated.
The main wheels unload as lift and thrust build. Wheel release preserves velocity.
The state tracks seconds since liftoff up to three seconds for the pitch gain transition.
Crash classification remains pending.

The jet response includes bank compensation and a wings-level normal acceleration correction for a curved Earth.
The pitch limiter uses the smaller of the configured positive angle limit and the current stall angle, and more with thrust vectoring: version 7.
The piston response uses a flap-dependent trim speed. These are rate models without inertia tensors.
The clean level trim helper balances vertical and axial forces at the requested speed and local radius.
The caller sets the initial attitude, velocity, gear and throttle. No altitude target is stored.

## Presentation

`interpolated(snapshot, fraction)` gives the state to draw. It is for display only and must not be fed back.

## Version 2 flight data
Use `load_aircraft_configuration` for physics-only files or complete aircraft. The full definition loader
requires model keys. Loadout mass is fixed when the configuration is copied. Remaining fuel mass is dynamic.

Version 2 extends the configuration and snapshot schema. Wheel dynamics remain pending.
A version 1 aircraft file must be migrated before loading. See `assets/aircraft/f16c/aircraft.cfg` for a complete
example and `docs/migration/FLIGHT_MODEL_REFERENCE.md` for the parameter definitions.

All keys for the selected profile are required. The loader rejects missing, unknown, non-finite and out-of-range
values with the key and file name. Only the loader converts degrees to radians, per-degree slopes to per-radian
slopes, and hourly consumption coefficients to SI. Speeds in files are m/s.

| Group | Meaning |
| --- | --- |
| `aero.*` | Wing geometry, lift curve, stall and post-stall slopes, drag polar, gear, hook, wave and side coefficients |
| `response.*` | Positive pitch, roll and yaw rate magnitudes, reference speed, signed load limits in g, angle limit (zero disables it), never-exceed and approach speeds |
| `gear.*` | Extension speed limit (zero for fixed gear), rolling friction on paved and rough surfaces, scrub, brake deceleration, steering rate and pitch limit |
| `flaps.*` | Automatic scheduling, angle with gear extended, changes in lift, peak lift and drag per degree, indexed settings and takeoff index |

`flaps.count` is an integer from 1 to 32. Indices start at zero. Each `flaps.<index>` has an `angle_deg` and
`limit_m_s`. Both are zero at index zero. Subsequent angles strictly increase and have positive speed limits.
The simulation owns the actuator angles. Presentation reads them from snapshots.

`engine.kind` selects exactly one parameter group.

- `jet` requires `jet.dry_thrust_n`, `jet.wet_thrust_n`, `jet.dry_tsfc_kg_per_n_h` and `jet.wet_tsfc_kg_per_n_h`.
  Both wet values are zero without afterburner. Otherwise wet thrust is total thrust above the dry rating.
  P03 applies wet TSFC only to the additional thrust above the dry rating.
- `piston` requires `piston.power_w`, `piston.static_thrust_n`, `piston.efficiency`, `piston.bsfc_kg_per_kwh`,
  `piston.stability_per_s` and `piston.trim_m_s`. The last two describe the legacy piston aircraft pitch response.
  Optional piston keys `piston.propeller_diameter_m`, `piston.reference_rpm` and `piston.climb_efficiency` must be supplied together. See [propeller performance](../reference/PROPELLER.md).

### State and event ownership

The simulation owns leading and trailing edge flap angles (positive deployed), angle of attack (positive nose above
air-relative velocity), sideslip (positive velocity toward the right wing) and load factor (non-gravitational
acceleration along body up divided by standard gravity). Angles are radians. Angles and load are sampled during force evaluation.
Actuators move before forces are evaluated. Display interpolation follows
the shorter arc for angle of attack and is linear for the other four fields.

With wheel dynamics, `on_ground` means any wheel in contact. Emit `kLiftoff` once on the tick the last wheel
leaves contact. The simulation reports closing speed at contact and supplies attitude and gear state for that tick.
The game derives bank and pitch and decides whether contact constitutes a crash. The load factor
includes the wheel impulse averaged over one full tick.

## Version 3 wheel data

Aircraft files require the `wheels.*` group shown in the four profiles. See
[parameter origins and unit conversions](../reference/GROUND_PARAMETERS.md).
An analytical test body may omit the optional rig when constructed directly in C++.
The nose, left main and right main report positive compression in metres, normal load in newtons
and lateral slip in m/s, positive toward wheel right. Display compression interpolates between ticks.
Forces and slip use the most recent tick. Snapshot fields default to zero until the contact step runs.
Recordings include the contract version and aircraft data hash. Version 2 recordings require re-recording.

## Version 4 speed brake and arresting hook

`AircraftControls` gains `speed_brake` and `hook_down`, `AircraftState` the actuators `speed_brake` and `hook` from 0 to 1 and
`cable_braking_m_s2`, which is above zero while a cable holds the hook. Both parts are optional in `AircraftConfiguration`; an aircraft without them
ignores the commands. `speed_brake.*` and `hook.*` in the aircraft file belong together: leave out the whole group or give all its keys.

`SurfaceQuery::arresting_cable` returns the cable within reach of a position, or nothing, which is the default. It is asked only
while a lowered hook rolls along. When the end of the hook crosses the cable, `kCableCaught` carries the ground speed in m/s.
Numbers and limits: [speed brake and hook](../reference/SPEED_BRAKE_AND_HOOK.md). Version 3 recordings require re-recording.

## Version 5 ground that moves

`SurfaceSample::velocity_ecef_m_s` is the velocity of the ground itself, zero on land, and `SurfaceKind::kDeck` a ship's deck. Wheels roll,
slip and close against that velocity, a parked aircraft starts with it, and `kSurfaceContact` and `kCableCaught` carry speeds relative to
it. The world moves its deck between steps only; during a step the answer is for the start of the step.

`ArrestingCable` gains `velocity_ecef_m_s` and `runout_m`. `arresting_cable` is asked with the position of the end of the lowered hook, no longer
with that of the aircraft, and returns the nearest cable. A hook catches with the wheels on the ground or with its end at most 5.5 in above
it. Numbers: [aircraft carrier](../reference/AIRCRAFT_CARRIER.md). Version 4 recordings require re-recording.

## Version 6 catapult

`SurfaceQuery::catapult` returns the catapult nearest to a nose wheel, or nothing, which is the default: both ends of the way of its
shuttle, the velocity of the deck, and the most energy it can give. It is asked while an aircraft with `launch_bar` is on its wheels.

`AircraftState` gains `catapult` (free, held or in the stroke), `catapult_ready_s` and `catapult_end_m_s`. `kCatapultFired` carries the speed over
the deck that the stroke will end with, `kCatapultLetGo` the speed it did end with. There is no new control: full throttle with free
brakes for two seconds fires it. Numbers: [aircraft carrier](../reference/AIRCRAFT_CARRIER.md). Version 5 recordings require re-recording.

## Version 7 thrust vectoring

`AircraftConfiguration` gains the optional `vectoring`: the angle of the nozzles at full stick, the arm from the centre of mass to their
hinge, and the angle of attack they can hold. In files these are `vectoring.angle_deg`, `vectoring.arm_m` and `vectoring.alpha_limit_deg`,
all three or none, for a jet only. There is no new control: the nozzles follow `AircraftState::elevator`.

`vectoring_authority` compares the moment of the nozzles with the one of the air that lowers the nose, 0 to 1. `controlled_alpha_rad` is the
angle of attack that full back stick holds. Aircraft without `vectoring` fly exactly as before. Numbers: [F-22A](../reference/F22A.md).
Version 6 recordings require re-recording.

## Version 8 nose wheel

`AircraftState` gains `nose_wheel_rad`, positive to the right. With the optional `wheels.steer_until_m_s` the wheel follows the pedals at no
more than 1 rad/s, only on the ground, up to that speed over the ground, and no further than `nose_wheel_limit_rad`. From that speed on, in the
air and on a catapult it is held straight. Without the key the pedals move it directly, as before. A castering wheel keeps 0. Numbers:
[ground parameters](../reference/GROUND_PARAMETERS.md). Version 7 recordings require re-recording.

## Version 9 engine start

`AircraftControls` gains `engine_on`, which is true unless the caller says otherwise, and `AircraftState` gains `engine_speed`: 0 stands still, 1
is idle and everything above it. It rises in 30 s while the engine is on and has fuel, and falls in 20 s otherwise; both times are estimated.
`AircraftState::throttle` follows the lever only at 1 and is 0 below, so an engine that does not run gives no thrust and burns no fuel. An
aircraft whose engine stays on flies exactly as before. Version 8 recordings require re-recording.
