# Testing

```sh
tools/dev test headless-debug       # logic and simulation, about a second
tools/dev test headless-sanitize    # the same under ASan and UBSan
tools/dev test macos-release        # everything, including drawing and windows
ctest --preset macos-release -R "free fall" -V      # one test, with output
ctest --preset macos-release -LE "graphics|window"  # leave out what needs a GPU or desktop
```

| Kind | Where | Needs |
| --- | --- | --- |
| Core: scheduler, config files, checksums, resources | `test_core.cpp` | nothing |
| Simulation: geodesy, frames, signs, integration, contact, determinism | `test_simulation.cpp` | nothing |
| Speeds, parts, cockpit and stores of each aircraft that was built for Circuit | `test_fleet.cpp` | nothing |
| Aircraft data, control-surface directions, runway geometry | `test_aircraft_and_world.cpp` | nothing |
| Command line, camera, settings, input | `test_game.cpp` | nothing |
| Choosing keys and buttons: names, settings file, the page that listens | `test_controls.cpp` | nothing |
| Flight cameras: clear of ground and airframe, steadiness | `test_flight_cameras.cpp` | nothing |
| Key timing at several frame rates, recording and replay | `test_input_replay.cpp` | nothing |
| `simulation/` includes nothing it must not | `CheckSimulationIncludes.cmake` | nothing |
| Drawing, resizing, unreadable assets, sky | `test_rendering.cpp` | GPU (label `graphics`) |
| Gamepads and joysticks, with virtual devices | `test_controllers.cpp` | the application's libraries |
| Real windows: resize, fullscreen, focus, close | `test_window.cpp` | desktop session (label `window`) |
| Missing and corrupted data files | `CheckDamagedInstall.cmake` | built application |

`tests/fixtures/flight_reference_scenarios.json` holds the 22 flight scenarios, **derived** values exercised through the unrounded table described in `tests/fixtures/README.md`. Tolerances and their
meaning: `docs/specifications/VALIDATION.md`. `tools/check_package.sh` checks a finished package.

## Writing tests

- Test names are sentences about behaviour. The name alone should tell a reader what broke.
- Get expected values from mathematics or a published source. The free-fall test uses the closed form of the integrator,
  including its known error of g·T·h/2, so the tolerance can be 10 µm instead of a metre.
- Choose inputs away from exact boundaries, unless the boundary is the subject.
- Off-screen frames are repeatable: the same scene gives identical pixels on the same machine. Compare pictures from one
  run with each other, not with stored images from another GPU.

## Looking at the result

```sh
build/macos-release/game/Circuit.app/Contents/MacOS/Circuit \
    --headless --view rear --controls 1,0.5,0 --frames 60 --size 1920x1080 --screenshot /tmp/rear.png
```

Views: `quarter left right front rear top runway`. `--headless` advances one simulation step per frame, so surfaces have
finished moving after 60 frames. Attach pictures to pull requests that change them.

## Continuous integration

`.github/workflows/ci.yml` builds and tests the headless presets on macOS and Windows, checks formatting, and builds and
packages the application. Drawing and window tests are left out because hosted runners have no dependable GPU. Linux is
not covered yet: run the headless presets there yourself.

### Automatic circuit

Run `ctest --preset headless-release -R "scripted pilot" --output-on-failure` after building.
The C172S and F-16C each start at rest on the standard flat airfield, fly right traffic, land
and brake to a stop. The pilot reads state and sends regular controls at 60 Hz. The test checks
the game's touchdown rules and the entire rollout against the runway edges. It uses still air,
fixed sea-level density and a local field centred at zero latitude and longitude.
