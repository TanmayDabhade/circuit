# Simulation contracts, version 1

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

## What version 1 simulates

Actuators, gear travel, gravity along the ellipsoid normal, and ground contact that stops the aircraft. **No aerodynamics,
thrust, fuel burn, wheels or crash rules.** `EnvironmentState` is accepted and unused. `kLiftoff` is reserved. This is
stated in `aircraft_simulation.h` so that nobody mistakes it for a flight model.

## Presentation

`interpolated(snapshot, fraction)` gives the state to draw. It is for display only and must not be fed back.
