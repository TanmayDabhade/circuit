# Circuit engineering agreement

Circuit is a native C++20 flight simulator for macOS and Windows: CMake, SDL3 for windows and input, Google Filament
for rendering (Metal on macOS, Vulkan on Windows), glm in double precision for the simulation. There is no engine
editor. These rules bind everyone who changes the repository, people and agents alike.

Read this file, then the task, then the documents the task touches. The repository is the source of truth: check
claims against code and run commands rather than trusting an earlier summary.

## Architecture principles

1. **The simulation knows nothing about presentation.** `simulation/` includes only itself, glm and the standard
   library. A test enforces it.
2. **Dependencies point one way:** `game -> engine, world, aircraft -> simulation`. `engine` does not know about
   aircraft or airfields. `aircraft` and `world` do not know about rendering.
3. **SDL and Filament stay private to `engine/`.** Their headers never appear in a header outside `engine/rendering`
   or `engine/platform`. (`game/main.cpp` includes `SDL_main.h` for the Windows entry point.)
4. **The simulation advances in fixed 1/60 s steps** and is deterministic: same state, controls and environment give
   the same bits on the same build. Rendering interpolates between the last two steps and never writes back.
5. **Add an abstraction when a second user needs it,** not before. No manager singletons, service locators or event
   buses. The log is the only process-wide mutable state.

## Directory responsibilities

| Directory | Contains | May depend on |
| --- | --- | --- |
| `simulation/` | Contracts, geodesy, the aircraft step. No I/O, clocks, threads or allocation in a step | glm |
| `aircraft/` | Reading `aircraft.cfg`, posing the 3D model from actuator state | `simulation`, `engine/core` |
| `world/` | Airfield geometry and the matching `SurfaceQuery` | `simulation`, `engine/core` |
| `engine/core/`, `engine/input/` | Logging, errors, files, resources, fixed-step scheduling, input state | glm |
| `engine/platform/` | Windows, events, user folders, PNG output | SDL3 |
| `engine/rendering/` | The renderer and the sky model | Filament |
| `game/` | Entry point, settings, camera, controls, scene assembly, main loop | everything above |
| `shaders/` | Filament material sources (`.mat`) and shared GLSL | |
| `assets/` | Runtime data and its credits | |
| `tests/` | Unit, rendering, window and installation tests | |
| `cmake/`, `tools/` | Build modules and developer scripts | |
| `website/` | The download page; `tools/make_website.py` fills it in | |

Create a new top-level directory only together with working code that needs it.

## Ownership

One writer at a time for each shared file. Changing one needs the owner's agreement in the task description:

- contracts: every header in `simulation/`, and `docs/specifications/`
- dependencies: `cmake/Dependencies.cmake`, `cmake/Filament.cmake`, `tools/requirements.txt`
- build: `CMakeLists.txt`, `CMakePresets.json`, `cmake/`, `.github/`
- this file

Who leads which paths: `docs/engineering/MODULE_OWNERSHIP.md`. A task lists the paths it may change. Need another one? Stop and ask. Never overwrite, reformat or revert someone
else's uncommitted work.

## Code

Details and examples: `docs/engineering/CODING_STANDARDS.md`. The essentials:

- **Names:** `Types`, `functions_and_variables`, `kConstants`, `private_members_`, `lowercase` namespaces, `snake_case`
  files.
- **Units in every name that has one:** `height_m`, `speed_m_s`, `pitch_rad`. SI and radians inside; convert at the
  boundary, and only there.
- **Precision:** simulation state and transforms are `double`. `float` is for data handed to the GPU.
- **Memory:** RAII. No owning raw pointers, no naked `new`/`delete`. A reference or raw pointer never owns.
- **Errors:** expected failures return `core::Result` with a message that names the file or key. Exceptions are for
  programming errors. Never continue silently with a substitute asset or a default for missing data.
- **Threads:** everything runs on the main thread; Filament has its own. Introduce another only with a decision
  record that states who owns what and how it stops.
- **Comments** say why, state units and contracts, or cite a source. They do not restate the code.
- **Formatting:** `tools/dev format`. Do not reformat unrelated code.

## Coordinates and quaternions

Full specification: `docs/specifications/SIMULATION_CONTRACTS.md`.

- **ECEF** (WGS84, metres, double) is the authoritative position frame.
- **Local / render frame:** +X east, +Y up, -Z north. **Body frame:** +X right wing, +Y up, -Z nose. The two use the same
  axes, so no swap exists between simulation and rendering.
- `a_from_b` takes b-coordinates to a-coordinates: `ecef_from_body * nose`. Quaternions are `glm::dquat`, unit length,
  constructed as (w, x, y, z).
- Body rates are right-handed: +x nose up, **+y nose left, +z left wing down**. Use `pilot_rates()` for cockpit signs.

## Tests

- New behaviour comes with a test that fails without it. A bug fix starts with the failing test.
- Prefer closed-form or published values to numbers copied from the program's own output.
- Say where every tolerance comes from. Do not loosen one to make a test pass; find the cause.
- Tests must not depend on the network, the working directory, the wall clock or each other.
- Run `tools/dev test headless-debug` always; `headless-sanitize` for simulation or core changes; `macos-debug` for
  anything visible, and look at the picture.

## Dependencies

Only official upstream releases, pinned by version and SHA-256, with a compatible licence. Adding or upgrading one
needs a decision record in `docs/decisions/`. Players must never need a runtime, SDK or network connection. No Rust or
Cargo. Filament's version is locked to the compiled material format: upgrade it on all platforms at once.

## Commands

```sh
tools/setup_cloud.sh                # once on Linux and in cloud sessions
tools/dev setup                     # once on a Mac; Intel Macs build Filament here
tools/dev build | test              # default preset macos-debug; headless-debug on Linux
tools/dev run                       # default preset macos-release, because Debug is slow
tools/dev test headless-debug       # seconds, no graphics libraries needed
tools/dev format | lint
tools/dev package                   # dist/*.zip, then tools/check_package.sh
```

Windows: `tools\dev.cmd`, same commands apart from setup, format and lint. More in `docs/engineering/BUILD_GUIDE.md`.

## Documentation

Update the document that describes what you changed, in the same change. `docs/migration/MIGRATION_TRACKER.md` when a
feature moves from the old simulator, `CHANGELOG.md` for anything a player or developer notices, a decision record for
choices that are expensive to reverse. Write for someone who was not there.

## Git

- One task, one branch from current `origin/main`: `git switch -c <type>/<task> origin/main`. Never reuse a merged branch.
- Every pull request targets `main`, not another branch.
- Conventional Commits: `feat(simulation): ...`, `fix(rendering): ...`. Small commits that each build.
- Never push to `main`, force-push, or merge your own pull request. The project owner merges.
- Never create a tag, release or published package without the owner's explicit authorization.
- Do not mention AI tools or assistants in commit messages or pull requests.
- Never commit credentials, tokens, keys, development secrets, build output, `.deps/`, `dist/` or personal paths.

## Cloud sessions

Details: `docs/engineering/CLOUD_DEVELOPMENT.md`.

- Assume nothing outside this repository: no local folders, no earlier conversation, no other agent's files.
- Prepare with `tools/setup_cloud.sh`. Linux builds and tests everything except the application; it cannot draw.
- Run every test that can run there. In the pull request list what could not: macOS, Windows, drawing, windows, sound.
- Do not change another agent's modules without agreeing on the shared interface first, in a pull request of its own.
- Keep a pull request to one change that can be reviewed alone. Push work in progress before the session ends.

## Reference material

What is known from the old Rust simulator is in `docs/reference/` and `docs/migration/`; start with `docs/reference/README.md`. Numbers there are
labelled transcribed, derived, published or measured: keep the label when you use one, and never call a derived value verified.
The source is history at https://github.com/TanmayDabhade/flightsim (commit `42b3ad2`). Port behaviour deliberately, cite
the function, and record known defects instead of copying them. Never change that repository.

## Review

The reviewer reproduces the claim, then checks boundaries, units, signs, lifetimes, error paths and tests, using
`docs/engineering/REVIEW_TEMPLATE.md`. Contract and simulation changes need a reviewer who did not write them.

## Definition of done

- [ ] Acceptance criteria of the task are met, with evidence
- [ ] Builds without new warnings; tests, format check and lint pass
- [ ] Visible changes were looked at, not assumed
- [ ] Documents are current; no placeholder is presented as finished
- [ ] What was not verified (for example Windows) is stated plainly
- [ ] A handoff exists if someone else continues (`docs/engineering/HANDOFF_TEMPLATE.md`)

## Instructions for agents

- Stay inside the task's paths and scope. Do not "improve" neighbouring code.
- Check an API against the pinned headers in `.deps/` before using it; do not write calls from memory.
- Never claim a build, test or platform result you did not observe. Quote the command and its outcome.
- After losing context: re-read the task and handoff, look at `git status` and `git diff`, rerun the relevant tests.
- If two attempts at a problem fail, stop and reconsider the cause before a third.
- Ask before anything destructive, anything outside the repository, and anything that publishes.
