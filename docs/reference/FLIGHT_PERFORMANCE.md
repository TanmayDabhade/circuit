# Performance of the old flight model

All values are **derived** (see `README.md`) unless a column says published. Full tables: `data/flight_performance.json`. Conditions:
ISA, no wind, full fuel, the payload in `FLIGHT_MODEL_REFERENCE.md`, 60 Hz. Knots are true airspeed. "Max" means full afterburner.

| | F-16C | F/A-18C | C172S | DA40NG |
| --- | --- | --- | --- | --- |
| Stall, clean / landing, kt | 144.4 / 125.8 | 136.4 / 114.4 | 50.3 / 44.3 | 58.8 / 51.6 |
| Rotation cue, kt | 145.1 | 140.7 | 52.8 | 60.6 |
| Liftoff, kt / ground roll, m | 175.3 / 393 | 166.9 / 399 | 55.4 / 367 | 63.9 / 419 |
| Top speed at sea level, kt | 771.7 | 716.8 | 122.9 | 153.1 |
| Mach at 10,973 m, max | 1.726 | 1.557 | | |
| Best climb, ft/min at kt | 51,277 at 585 | 43,163 at 575 | 704 at 93 | 1,096 at 90 |
| Ceiling, ft | 71,522 | 67,585 | 15,748 | 21,982 |
| Best sustained turn at sea level | 19.3°/s, 5.79 g | 19.1°/s, 5.19 g | 20.9°/s, 1.74 g | 26.3°/s, 2.41 g |
| Peak roll rate, °/s | 269.3 | 217.7 | 68.7 | 72.3 |
| Best lift/drag, at kt | 10.7 at 263.5 | 10.5 at 249.2 | 12.2 at 74.5 | 17.3 at 83.9 |
| Endurance at sea level, full power, min | 11.7 | 15.2 | 240.5 | 185.7 |
| Braked roll from approach speed, m | 546 | 434 | 131 | 159 |

## Against published figures

Light aircraft at certified maximum weight, which is heavier than the game's:

| | Derived | Published | Difference |
| --- | --- | --- | --- |
| C172S at 1,157 kg: stall clean / landing | 52.8 / 46.5 kt | 53 / 48 KCAS | -0% / -3% |
| climb at sea level | 591 ft/min | 730 ft/min | **-19%** |
| takeoff ground roll | 456 m | 293 m | **+56%** |
| ceiling | 13,450 ft | 14,000 ft | -4% |
| top speed at sea level (game weight) | 122.9 kt | 126 kt | -2% |
| DA40NG at 1,310 kg: climb at sea level | 964 ft/min | 651 ft/min | **+48%** |
| landing stall | 53.9 kt | 58 KCAS | -7% |
| takeoff ground roll | 506 m | 397 m | **+27%** |

Published sources: Cessna 172S pilot's operating handbook (sea-level performance section), AOPA's 172S data, and Diamond's DA40
specification page and 2025 brochure, page 11. They were read for the assessment; check a figure in the flight manual before
making it a hard limit. For the jets only general fact sheets were available, so their targets are provisional.

**Cause of the light-aircraft errors:** one constant propeller efficiency, chosen to give the right top speed, makes thrust wrong at
low speed. Efficiency has to depend on advance ratio.

## Integration error

Position error after a 20 s pull and roll, against a run at 1,920 Hz, in metres. It halves with the step, as a first-order
method should.

| Step rate | F-16C | F/A-18C | C172S | DA40NG |
| --- | --- | --- | --- | --- |
| 30 Hz | 71 | 48 | 14 | 7.6 |
| 60 Hz | 35 | 24 | 6.7 | 3.7 |
| 120 Hz | 17 | 11 | 3.3 | 1.8 |
| 240 Hz | 8 | 5 | 1.5 | 0.85 |

This is the difference between two solutions of the same model, not between the model and an aircraft.

## Terms left out by a rotating, curved Earth

Coriolis acceleration is at most 0.036 m/s² at 250 m/s. Flying level around the curve needs v²/R: 0.010 m/s² at 250 m/s and
0.014 m/s² at 300 m/s. The Python port uses a flat frame, so it lacks the second; an ECEF simulation has it.
