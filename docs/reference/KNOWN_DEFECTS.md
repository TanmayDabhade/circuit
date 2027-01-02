# Known defects of the old simulator

Found by reading and recalculating, in the assessments of commit `42b3ad2`; the old program was not run. Files are in `game/src/` there.
Line numbers refer to that commit. Do not port one silently: fix it and record the difference in `docs/migration/MIGRATION_TRACKER.md`, or keep
it with a comment and a test that names it.

| Id | Severity | Subject | In Circuit |
| --- | --- | --- | --- |
| N01 | high | `read_controls`: several fixed steps can use prior sample | Resolved in D9: `game/step_input.*` gives key changes to the step in which they happened |
| N02 | high | `read_controls`: 2.0, F16 target can reach 9.4 rad/s before cross terms | Prevented by `sanitized()` |
| N03 | high | `step_ground`: 77.950 m/s then 80 on transition | Open, v0.0.4 |
| N04 | medium | `add_en`: longitude delta enormous | `geodesy` handles the poles; offsets are not ported |
| N05 | medium | `throttle_for`: zero times infinite drag yields NaN | Open, v0.0.3 |
| N06 | medium | `step_air`: fallback lift parallel to flow | Open, v0.0.3 |
| N07 | high | `collide`: remote can lag 24 m before additional latency, threshold 11 m | Left out: aircraft of different players do not collide |
| N08 | medium | `step`: 6 m between samples can miss narrow footprint or misclassify edge | Open, v0.0.4 |
| N09 | medium | `decode`: finite values can be outside f32 range | Prevented by `net::decode`, which limits position and speed |
| P01 | high | `task_text`: cue near 138.91 kt equivalent | Open, v0.0.3 |
| P02 | medium | `step_systems`: blowback at about 244 kt equivalent | Open, v0.0.3 |
| P03 | medium | `fuel_flow`: 4.539 kg/s | Resolved in D5: incremental thrust |
| P04 | high | `touchdown_fault`: fault returns None given that state | Open, v0.0.4 |
| P05 | medium | `step_ground`: constant brake even with unloaded wheels | Open, v0.0.4 |
| P06 | medium | `step`: requires positive elevator and runway | Open, v0.0.4 |
| P07 | medium | `approach_throttle_holds_the_glide_path`: only checks open interval | Open, v0.0.3 |
| P08 | medium | `crash`: ECEF v and speed zero but fs.v and vs can remain nonzero | Open, v0.0.4 |
| P09 | medium | `step_air`: alpha may overshoot nominal maximum | Open, v0.0.3 |
| N10 | high | `reset`: same position from modulo 4 or 6, repeat parking when stand count exhausted | The relay gives every player a starting place of their own (`Welcome::slot`) |
| P10 | medium | `performance_matches_the_real_aircraft`: 51.63 kt at game weight lies in 46–54 band. Same coefficients at 1310 kg imply 53.95 kt versus published 58 KCAS. | Open, v0.0.3 |

Also: drag falls after the stall; engines have no idle thrust and no spool-up; gear speed limits exist in the data but nothing uses them; one
propeller efficiency serves all speeds, which causes the climb and takeoff errors in `FLIGHT_PERFORMANCE.md`.

## Details

### N01: `input.rs`, `read_controls`, lines 29-64

- Case: 100 ms render stall across pitch press
- Expected: same tick commands for same timestamped edges
- Happens: several fixed steps can use prior sample
- Why: Update ramps after fixed loop, sim.rs:223 reads a frame resource
- Remedy: queue timestamped edges, ramp in tick
- Test: replay at 30/60/144 Hz and with hitch, diff commands and trajectory
- Confidence: high

### N02: `input.rs`, `read_controls`, lines 43-62

- Case: sensitivity 2, hold roll 0.3 s
- Expected: unit stick per flight.rs:21-27
- Happens: 2.0, F16 target can reach 9.4 rad/s before cross terms
- Why: game.rs:251-252 permits 2, ramp saturates before multiplication, flight.rs:283,380 has no clamp
- Remedy: validate loaded sensitivity, scale response then bound authority
- Test: sweep 0.3 to 2 and malformed settings, assert abs <= 1 at step boundary
- Confidence: high

### N03: `flight.rs`, `step_ground`, lines 521-549

- Case: 80 m/s after forces, pitch 13 degrees
- Expected: same horizontal speed as displayed until lift
- Happens: 77.950 m/s then 80 on transition
- Why: to_air:483 removes cosine while friction and lift use scalar speed
- Remedy: define scalar as along-track ground speed and integrate consistently
- Test: hold pitch, compare integrated runway distance to speed sum and exit velocity
- Confidence: high

### N04: `geo.rs`, `add_en`, lines 65-85

- Case: east offset 1 km at 90 degrees
- Expected: finite well-defined destination or unsupported-domain result
- Happens: longitude delta enormous
- Why: m_lon proportional to cos latitude, no pole policy or output wrap
- Remedy: limit region or use ECEF/geodesic displacement
- Test: near-pole, dateline and map-edge round trips with explicit tolerances
- Confidence: high

### N05: `flight.rs`, `throttle_for`, lines 247-256

- Case: zero speed with full fuel
- Expected: explicit unsupported trim
- Happens: zero times infinite drag yields NaN
- Why: qs zero in cl denominator, game.rs:429 uses positive speed today
- Remedy: require finite inputs and positive dynamic pressure, return infeasible
- Test: zero, subnormal, NaN speed and unachievable glide
- Confidence: high

### N06: `flight.rs`, `step_air`, lines 345-367

- Case: flow parallel to body up at 50 m/s
- Expected: lift does zero work
- Happens: fallback lift parallel to flow
- Why: projection vanishes then uses u with nonzero post-stall coefficient
- Remedy: fade lift near degenerate projection and define reverse-flow regime
- Test: sweep through both vertical flow directions, log force dot velocity and continuity
- Confidence: high

### N07: `net/mod.rs`, `collide`, lines 776-804

- Case: two jets crossing at 200 m/s each, 30 Hz
- Expected: same contact decision on peers
- Happens: remote can lag 24 m before additional latency, threshold 11 m
- Why: interp.rs:14,96-118 samples delayed pose against current fixed state only once per frame
- Remedy: align ticks and sweep relative segments, or make contacts cosmetic
- Test: crossing and grazing passes with jitter at varied frame rates, compare both peers
- Confidence: high

### N08: `sim.rs`, `step`, lines 290-321

- Case: cross thin obstacle at 360 m/s
- Expected: first contact at boundary
- Happens: 6 m between samples can miss narrow footprint or misclassify edge
- Why: only final geodetic point and gear height tested, no wing extent
- Remedy: sweep old to new against candidate footprints and intersect terrain
- Test: synthetic 2 m wall between endpoints and runway lip under diagonal track
- Confidence: high

### N09: `net/proto.rs`, `decode`, lines 245-267

- Case: finite position outside world or invalid simulation epoch
- Expected: discard implausible samples before rendering
- Happens: finite values can be outside f32 range
- Why: reader:138-141 rejects nonfinite but does not bound position, velocity or sender time
- Remedy: enforce plausible radius, time and motion, reset interpolation on discontinuity
- Test: property test valid envelope, out-of-domain samples leave previous pose finite
- Confidence: high

### P01: `game.rs`, `task_text`, lines 991-998

- Case: F16 at RKAM 900 m, 145.11 kt TAS
- Expected: rotate cue at 145.11 kt equivalent
- Happens: cue near 138.91 kt equivalent
- Why: flight.rs:178-184 uses RHO0, :525 compares raw speed and hud.rs:266 shows TAS
- Remedy: label TAS and EAS, use common EAS thresholds for rotation and specified limits
- Test: compare BHAL and RKAM cues at matching dynamic pressure
- Confidence: high

### P02: `flight.rs`, `step_systems`, lines 298-318

- Case: F18 selected HALF at 255 kt TAS at 900 m
- Expected: if pressure-limited, remain below 250 kt equivalent
- Happens: blowback at about 244 kt equivalent
- Why: raw TAS drives VFE while game.rs:1114 uses EAS for VNE, gear vle_kt has no consumer
- Remedy: specify each speed basis, apply hysteresis, add gear warning and match UI
- Test: sweep up and down at two altitudes with gear and flaps, check warning and state
- Confidence: high

### P03: `flight.rs`, `fuel_flow`, lines 232-242

- Case: full burner F16 sea level
- Expected: 6.914 kg/s if TSFC_AB describes full thrust
- Happens: 4.539 kg/s
- Why: AB coefficient applies to increment only, aircraft.rs:58-60 does not specify incremental convention
- Decision: use incremental thrust for the simulator. No measured fuel flow is implied
- Test: tabulate 0, 0.9, 1 throttle and fuel exhaustion against declared flow
- Confidence: medium

### P04: `sim.rs`, `touchdown_fault`, lines 186-211

- Case: gear locked, runway, 0 bank, +35 degrees pitch, 1 m/s sink with sideways drift
- Expected: reject impossible tail or lateral contact for realism
- Happens: fault returns None given that state
- Why: no upper pitch, crab or slip test, flight.rs:493-502 discards lateral energy
- Remedy: add envelope and contact-point velocities, keep assist selectable
- Test: boundary table with pitch, offset, side speed and sink independently varied
- Confidence: high

### P05: `flight.rs`, `step_ground`, lines 512-524

- Case: lift approaches weight, full brake at speed
- Expected: braking limited by normal force
- Happens: constant brake even with unloaded wheels
- Why: rolling term scales with load but brake term does not, steering independent of lateral grip
- Remedy: load-limited friction circle and bounded steering in realism mode
- Test: coast/brake distance at 0, 50, 99 percent unloading, skid turn
- Confidence: high

### P06: `sim.rs`, `step`, lines 254-266

- Case: positive excess lift with neutral stick
- Expected: physical mode leaves ground
- Happens: requires positive elevator and runway
- Why: explicit 1.02 g and control gates, game rule
- Remedy: preserve guided mode, separate contact release from rule penalty
- Test: runway and taxiway at 1.01 and 1.03 g, with and without pitch
- Confidence: high

### P07: `flight.rs`, `approach_throttle_holds_the_glide_path`, lines 838-846

- Case: any incorrect but interior throttle
- Expected: test detects glide deviation
- Happens: only checks open interval
- Why: flight.rs:247-264 approximates equilibrium without proving trim
- Remedy: run actual config through descent and track path error
- Test: perturb trim by 10 percent and ensure trajectory gate catches it
- Confidence: high

### P08: `sim.rs`, `crash`, lines 162-169

- Case: impact with nonzero airborne velocity
- Expected: terminal snapshot internally consistent
- Happens: ECEF v and speed zero but fs.v and vs can remain nonzero
- Why: fixed loop returns early after crash at 234, stale local telemetry persists
- Remedy: save impact data separately then reset all current motion
- Test: after crash inspect both representations for 120 ticks and replay reset
- Confidence: high

### P09: `flight.rs`, `step_air`, lines 372-413

- Case: enter high alpha from below with elevator held
- Expected: hard protection only if guaranteed by design
- Happens: alpha may overshoot nominal maximum
- Why: command shaping precedes lagged rates and flight path changes, lift clamp differs from measured body g
- Remedy: document soft envelope, instrument maxima, add explicit mode if hard limits required
- Test: high-rate pull across stall with forward and inverted starts, record excursions
- Confidence: high

### N10: `game.rs`, `reset`, lines 401-425

- Case: IDs 1 and 5 at BHAL same runway start, or 1 and 7 on approach
- Expected: nonoverlapping assigned spawns
- Happens: same position from modulo 4 or 6, repeat parking when stand count exhausted
- Why: net/mod.rs:316-318 assigns pilot ID directly, up to 32 peers in net/proto.rs:21. Movement can trip net/mod.rs:780.
- Remedy: reserve separated slots, queue excess and expire reservations on departure
- Test: simulate simultaneous starts from 1 to 32 and rejoin with recycled IDs, assert separation or explicit wait
- Confidence: high

### P10: `flight.rs`, `performance_matches_the_real_aircraft`, lines 599-621

- Case: DA40 NG, 42 degree landing flap, standard sea-level, 1200 kg then 1310 kg
- Expected: validate a named weight and airspeed convention against an independent reference
- Happens: 51.63 kt at game weight lies in 46–54 band. Same coefficients at 1310 kg imply 53.95 kt versus published 58 KCAS.
- Why: Internal bands use full game mass, while Diamond quotes MTOM. See report 06 for reference and limitations.
- Remedy: pin aircraft variant, mass, speed definition, configuration and atmosphere with each target
- Test: separate game-weight acceptance and documented MTOM validation cases, flag unexplained deviations
- Confidence: high
