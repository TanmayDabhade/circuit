# Derived flight regression data

Run `ctest --preset headless-debug -R "Flight scenario"` for all 22 cases. Regenerate the compact table
with `python3 tools/reference/scenario_table.py > tests/fixtures/flight_checkpoints.txt` (Python 3.10+).
The converter checks the rounded results against the JSON before emitting unrounded numeric data.
The Python port derives the reference. No original simulator output was captured.

Each scenario header contains its ID, aircraft, ground flag, flap index, lever, gear, flap angles in
degrees, alpha in radians, speed and local velocity in m/s, commanded pitch in degrees, stop and landing
flags, then the segment count. Segments contain start and exclusive end ticks, pitch, roll, yaw,
throttle rate and brake. The event name, event tick and sample count precede the sample rows.
Samples contain tick, local x/y/z in metres, speed in m/s, quaternion x/y/z/w and fuel in kg.

The flat replay exercises the production lift, drag, flap, propulsion and rate equations with legacy
constants. Its adapter supplies the original atmosphere, control timing, scalar ground roll, liftoff,
fuel exhaustion order and local integration. It compares position, speed, attitude, fuel and event timing
at the tolerances in VALIDATION.md. The separate ECEF run checks finite state, unit attitude, elapsed
ticks and nonnegative fuel. Ground motion in the application awaits G1–G4.

For every tick, generate the table with `--all` instead, run the same tests, then regenerate the compact
table. The expanded table has 65,351 steps plus 22 initial states. Keep only the compact table in Git.
Regenerate with `python3 tools/reference/scenario_table.py > tests/fixtures/flight_checkpoints.txt`
(Python 3.10+). The converter verifies the rounded reference against the JSON and stores unrounded
initial states, control segments, checkpoints and endpoints. Use `--all` to inspect every tick.
These values are derived from the Python port. No original simulator output was captured.
