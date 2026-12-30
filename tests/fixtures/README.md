# Derived flight regression data

Regenerate with `python3 tools/reference/scenario_table.py > tests/fixtures/flight_checkpoints.txt`
(Python 3.10+). The converter verifies the rounded reference against the JSON and stores unrounded
initial states, control segments, checkpoints and endpoints. Use `--all` to inspect every tick.
These values are derived from the Python port. No original simulator output was captured.

Run `ctest --preset headless-debug -R "Flight scenario"`. All 22 cases enforce initialization, finite
state, unit attitude, fuel floor and elapsed ticks. ST-1 matches the stationary model. AC-1, TO-1/2,
LD-1/2 and GH-1/2 need ground dynamics. AC-2, CL-1/2, CR-1/2, TU-1/2, SL-1/2, SS-1, FB-1/2 and AP-1/2
need airborne forces, engines and rate response. D7 supplies the profiles and completes the comparison.
The initial harness reports these gaps as expected differences.
