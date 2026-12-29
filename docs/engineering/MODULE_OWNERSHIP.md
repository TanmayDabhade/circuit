# Module ownership

The lead decides how a module works inside and reviews changes by others. "Owner" below means the project owner, a person.
Task lists of allowed paths overrule this page.

| Paths | Lead | Reviewer | Builds on Linux |
| --- | --- | --- | --- |
| `simulation/*.cpp`, new files in `simulation/` | Codex | Claude Code | yes |
| `tests/test_simulation*.cpp`, `tests/fixtures/`, `tools/reference/` | Codex | Claude Code | yes |
| `aircraft.cfg`: mass, aerodynamic, engine and gear keys | Codex | Claude Code | yes |
| `aircraft.cfg`: `model.*`, `surface.*`; `aircraft/model_pose.*` | Claude Code | Codex | yes |
| `world/` | Claude Code | Codex, for `SurfaceQuery` | yes |
| `engine/core/`, `engine/input/`, game logic without graphics | Claude Code | Codex | yes |
| `engine/rendering/`, `engine/platform/`, `shaders/`, `game/application.*`, `game/airfield_scene.*` | Claude Code | Owner, by looking | **no** |
| `assets/` | Claude Code | Owner, for licences | |
| `cmake/`, `CMakeLists.txt`, `CMakePresets.json`, `.github/`, `tools/` except `tools/reference/` | Claude Code | Codex | |
| `docs/reference/`, `docs/migration/` | whoever does the work | the other | |

## Shared interfaces

One writer at a time, and a pull request of its own that both agents and the owner have seen, before work that depends on it:

| Interface | Who proposes | Who must agree |
| --- | --- | --- |
| Existing headers in `simulation/`, `docs/specifications/` | either | both |
| `aircraft/aircraft_definition.*` | either | both |
| Source lists in `simulation/CMakeLists.txt`, `tests/CMakeLists.txt` | either; add lines only | nobody |
| `cmake/Dependencies.cmake`, `cmake/Filament.cmake`, `tools/requirements.txt` | either, with a decision record | owner |
| `AGENTS.md`, `CLAUDE.md` | either | owner |

A change of meaning in a contract raises `kContractVersion`.

## Safe to do at the same time

| Codex | Claude Code | They meet at |
| --- | --- | --- |
| Atmosphere, aerodynamics, engines | Cameras, on-screen text, moving gear, detail levels | nothing |
| Ground handling | Terrain and its surface query | `SurfaceQuery`, unchanged |
| New configuration fields | Drawing the state they create | contract version 2, landed first |

Not at the same time: two changes to one header in `simulation/`, to `aircraft_definition.*`, or to the top-level build files.

## When both need the same file

1. Look at open pull requests before starting. An open one that touches the file goes first.
2. Otherwise describe the interface in a draft pull request and wait for agreement.
3. If a merge conflict appears in a file you do not lead, take their version and redo your change on it.
