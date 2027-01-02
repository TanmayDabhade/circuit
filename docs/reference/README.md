# Reference: what is known from the previous simulator

Circuit replaces a Rust simulator. This folder, together with `docs/migration/FLIGHT_MODEL_REFERENCE.md`, holds what was learned
from it, so that nobody needs its source code or the two assessments written about it. None of it is a design for Circuit;
specifications are in `docs/specifications/`.

| Document | Contents |
| --- | --- |
| `../migration/FLIGHT_MODEL_REFERENCE.md` | Every flight equation, constant and aircraft parameter |
| `FLIGHT_PERFORMANCE.md` | Performance that follows from them, compared with published figures |
| `WORLD_GENERATION.md` | The generated world: maps, noise, heights, airfields, tiles |
| `NETWORKING.md` | Protocol version 1, relay, smoothing, and what version 2 should change |
| `GAMEPLAY.md` | Starts, warnings, tower, flight plan, scoring |
| `AIRPORT_LIGHTS.md` | Lights of an airport, with sources |
| `AIRPORT_SIGNS.md` | Signs and taxi markings, with sources |
| `F16C_MODEL.md` | Joints, hinges, gear poses and materials of the aircraft model |
| `F16C_COCKPIT.md` | Sizes, places and movements in the cockpit, with sources |
| `F16C_STORES.md` | Missiles, bombs, tanks and pods: stations, weights, drag and shapes, with sources |
| `AIR_EFFECTS.md` | Flames, vortices, mist, contrails and smoke: when they show, with sources and estimates |
| `AIRCRAFT_CARRIER.md` | The ship: size, deck, wires, landing light and needles, with sources and estimates |
| `SPEED_BRAKE_AND_HOOK.md` | Speed brakes, arresting hooks and cables, with sources and estimates |
| `KNOWN_DEFECTS.md` | Twenty defects, with input, remedy and regression test |
| `F18C.md` | The F/A-18C: shape, flight data, cockpit and stores, with sources |
| `F35A.md` | The F-35A: shape, flight data, cockpit and stores, with sources |
| `F15E.md` | The F-15E: shape, flight data, cockpit and stores, with sources |
| `F22A.md` | The F-22A: shape, flight data, cockpit and stores, with sources |
| `ENGINEERING_DECISIONS.md` | What the assessments recommended, what was decided, and the lessons |

## How sure is a number?

Every table says which kind it holds. Never promote a number to a stronger kind without new evidence.

| Label | Meaning | Good for |
| --- | --- | --- |
| **Transcribed** | Copied from the Rust source and readable there | Exact port of the old behaviour |
| **Derived** | Computed by a Python re-implementation in `tools/reference/`. **Never compared with output of the Rust program** | Regression targets, until better exists |
| **Published** | From a manufacturer or a public body, source named | Judging realism |
| **Measured** | Produced by running a program, with the command recorded | Everything |

**No measured output of the Rust simulator exists.** Neither assessment was allowed to run it, and its 129 unit tests were
never seen to pass.

## Reproducing the derived data

Python 3.9 or later, standard library only:

```sh
python3 tools/reference/flight_scenarios.py   scenarios.json      # tests/fixtures/flight_reference_scenarios.json
python3 tools/reference/flight_performance.py performance.json    # docs/reference/data/flight_performance.json
python3 tools/reference/world_port.py check                       # properties the Rust tests assert
python3 tools/reference/world_port.py heights heights.csv         # docs/reference/data/world_heights.csv
```

On 2026-12-29 these reproduced the files in the repository. Another C library may change the last printed digit.

## Historical source

https://github.com/TanmayDabhade/flightsim at commit
[`42b3ad2`](https://github.com/TanmayDabhade/flightsim/tree/42b3ad228dd80cccdd7b221553d5266519fce96e). It is history: read it when a
document here is unclear, cite file and function, never change it. Game code is in `game/src/`, the F-16C model in `F16C/`.
