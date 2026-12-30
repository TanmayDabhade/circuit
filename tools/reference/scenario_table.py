"""Write unrounded regression checkpoints to stdout. Use --all for every tick."""
import json
import sys
from pathlib import Path

from flight_scenarios import D, run

fixture = Path(__file__).resolve().parents[2] / "tests/fixtures/flight_reference_scenarios.json"
scenarios = json.loads(fixture.read_text(encoding="utf-8"))["scenarios"]
for scenario, (_, name, aircraft, initial, duration, controls, options) in zip(scenarios, D, strict=True):
    rows = []

    def observe(tick, state, x, z):
        if not tick:
            print(name, aircraft, int(state.ground), state.sel, state.thr, state.gear,
                  state.tef, state.lef, state.alpha, state.speed, *state.v,
                  options.get("hold_pitch_deg", 0), int(options.get("stop", False)),
                  int(options.get("land", False)), len(controls))
            for start, end, pitch, roll, yaw, throttle, brake in controls:
                print(round(start*60), round(end*60), pitch, roll, yaw, throttle, int(brake))
        rows.append((tick, x, state.alt, z, state.speed, *state.q, state.fuel))

    case = dict(aircraft=aircraft, init=initial, duration_s=duration, controls=controls, **options)
    _, _, result = run(case, observe=observe)
    if scenario["id"] != name or scenario["derived_reference"] != result:
        raise ValueError(f"{name} drifted from the checked-in fixture")
    stride = 1 if "--all" in sys.argv else round(duration * 60 / 5)
    samples = rows[::stride]
    if samples[-1] != rows[-1]:
        samples.append(rows[-1])
    event, details = next(iter(result["events"].items()), ("none", {"t_s": 0}))
    print(event, round(details["t_s"] * 60), len(samples))
    for row in samples:
        print(*row)
