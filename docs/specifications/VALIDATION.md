# Validation of the flight model

Three different questions, three kinds of test. Do not use one to answer another.

| Level | Question | Compared with |
| --- | --- | --- |
| 1. Port equivalence | Does the new code compute the old equations? | The derived scenarios, with the old constants selected |
| 2. Physical realism | Does it fly like the aircraft? | Published figures at the published weight and configuration |
| 3. Numerical soundness | Is the program well behaved? | Mathematics |

## Level 1

`tests/fixtures/flight_reference_scenarios.json`, 22 scenarios, same step and same input for each step.

| Quantity | Tolerance |
| --- | --- |
| Position | 0.01 m |
| Speed | 0.001 m/s |
| Attitude | 0.001° |
| Fuel | 0.0001 kg |
| Events | 1 step |

**The scenarios are derived, not verified.** They come from `tools/reference/flight_scenarios.py`; the Rust program was never run. Each
carries `status: "DERIVED from Python re-implementation; Rust capture NOT RUN"`. If the Rust source and a scenario disagree, the source wins:
correct the Python, regenerate, and record it. Passing level 1 means two readers understood the source alike, and says nothing about realism.

## Level 2

| Quantity | Light aircraft | Jets (provisional) |
| --- | --- | --- |
| Stall speed | 5% | 15% |
| Climb rate | 10% | 15% |
| Takeoff and landing roll | 15% | 15% |
| Top speed | 3% | 15% |
| Fuel flow | 10% | 15% |

Jet limits are wide because only fact sheets were found. A target names the aircraft variant, weight, configuration, atmosphere and kind of
airspeed, with its source. Circuit's v0.0.4 milestone asks for 10% on takeoff roll and liftoff speed.

## Level 3

- Same build, state and input: the same bits.
- Different compilers or processors: after 60 s of smooth flight 0.5 m, 0.05 m/s, 0.1°, 0.02 kg. Provisional; no cross-platform comparison has been made.
- Without thrust, energy does not grow beyond integration error; limit 0.1% per minute.
- Halving the step reduces the error by about half for a first-order method.
- Every value stays finite; quaternion length within 1e-10 of 1; fuel never negative.
- Geodesy round-trips within 1 mm, including poles and the date line.
