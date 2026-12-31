# Backlog, v0.0.2 to v0.1.0

Ordered by priority within a version. Each task fits one or two pull requests and can be given to one agent. Turn it into a task with
`TASK_TEMPLATE.md`. Sizes: S under a day, M a few days, L about a week or more; they are guesses.

"Linux" says whether a cloud session can finish it. **No** means it can be written there, but somebody must build it on a Mac or
Windows PC and look at it before it counts as done.

Always required as well: the definition of done in `AGENTS.md`.

## First: finish v0.0.1

| Id | Task | Lead | Depends on | Size | Linux |
| --- | --- | --- | --- | --- | --- |
| F1 | CI passes on GitHub | Claude Code | push authorized | S | yes |
| F2 | Windows works on a real PC | Claude Code + owner | F1 | M | no |
| F3 | Apple Silicon works on a real Mac | Claude Code + owner | F1 | S | no |
| F4 | Licence for code and F-16C model chosen: all rights reserved | Owner | | S | done |

- **F1:** Linux, macOS and Windows jobs are green on `main`, and packages can be downloaded from the run.
- **F2:** all tests pass including drawing and windows; the package runs from another folder on a PC without developer tools; pictures of all seven
  views match the Mac's in content and orientation. Then v0.0.1 may be tagged, by the owner.
- **F3:** the same on an arm64 Mac.
- **F4:** `LICENSE` exists, `assets/CREDITS.md` states the model's licence, and the README no longer forbids redistribution, or says why it does.

## v0.0.2 Aircraft rendering and camera

| Id | Task | Lead | Depends on | Size | Linux |
| --- | --- | --- | --- | --- | --- |
| R1 | Gear, doors, canopy, speedbrakes and leading-edge flaps move | Claude Code | | M | posing yes, look no |
| R2 | Chase, cockpit and fly-by cameras | Claude Code | | M | logic yes, look no |
| R3 | On-screen text | Claude Code | | M | no |
| R4 | LOD1 and LOD2 | Claude Code | | M | no |
| R5 | Upside-down stencils corrected | Claude Code | | S | no |
| R6 | Canopy and exhaust reviewed; frame-time baseline | Claude Code + owner | R1, R4 | S | no |

- **R1:** poses match `docs/reference/F16C_MODEL.md` within 0.1° at both ends, tested; half-way gear shows no part through the skin.
- **R2:** no camera enters the ground or the airframe in a test over 10,000 random states; the chase view does not jitter at 60 fps.
- **R3:** speed, altitude, heading and frame time readable at 1280x800 and at 2x scale; font licence in the credits.
- **R4:** switches by size on screen, with hysteresis; no visible jump in a recorded fly-by; tail lettering right on all levels.
- **R5:** every stencil reads the right way up; the tool or Blender change is repeatable.
- **R6:** 60 fps at 1920x1200, balanced, over 60 s on the development Mac, with the method of `PERFORMANCE.md`.

## v0.0.3 Flight dynamics and controls

| Id | Task | Lead | Depends on | Size | Linux |
| --- | --- | --- | --- | --- | --- |
| D1 | Contract version 2: aerodynamic, engine, flap and gear data; new state fields | Codex | | M | yes |
| D2 | Standard atmosphere | Codex | | S | yes |
| D3 | Scenario runner: the 22 scenarios in CTest | Codex | D1 | M | yes |
| D4 | Lift, drag, stall, flaps | Codex | D1, D2 | L | yes |
| D5 | Jet and piston engines, fuel | Codex | D1, D2 | M | yes |
| D6 | Rotation, trim, limiters | Codex | D4 | L | yes |
| D7 | Data for F-16C, C172S, F/A-18C, DA40NG | Codex | D4, D5, D6 | M | yes |
| D8 | Real atmosphere and new controls reach the simulation from `game/` | Claude Code | D1, D2 | S | logic yes |
| D9 | Input queued by step; recording and replay | Claude Code | D8 | M | yes |
| D10 | Gamepad and joystick with dead zones and curves | Claude Code | D9 | M | mapping yes, devices no |
| D11 | Propeller efficiency by advance ratio | Codex | D5, D7 | M | yes |

- **D1:** old tests pass; the parser rejects missing, unknown and non-finite values naming the key; the questions in `CODEX_HANDOFF.md` are answered.
- **D2:** matches published ISA tables at 0, 5, 11, 15 and 20 km within 0.1%.
- **D3:** all 22 load and run; each passes, or is listed as an expected difference with its reason. Before D4 to D7 most are expected to fail.
- **D4:** stall speed, best lift/drag and drag rise match `docs/reference/FLIGHT_PERFORMANCE.md` with the old constants; no force does work that lift must not (N06).
- **D5:** thrust and fuel flow match the reference; an empty tank stops the engine; the owner has decided P03.
- **D6:** trimmed level flight holds altitude within 10 m for 5 minutes hands-off; a million random steps stay finite under the sanitizers.
- **D7:** level 1 of `docs/specifications/VALIDATION.md` holds for all four, or the difference is recorded.
- **D8:** the environment at 5,000 m reaches the step; throttle, flaps, gear and brakes have keys and appear in `--help`.
- **D9:** the same key times give the same commands at 30, 60 and 144 fps and across a 100 ms stall (N01); one minute replays bit for bit.
- **D10:** never more than full deflection; unplugging a device centres its axes; two kinds of device tried by a person.
- **D11:** C172S and DA40NG climb within 10% and takeoff roll within 15% of the published figures at the published weights.

## v0.0.4 Ground handling and takeoff

| Id | Task | Lead | Depends on | Size | Linux |
| --- | --- | --- | --- | --- | --- |
| G1 | Swept contact with the surface | Codex | | M | yes |
| G2 | Sprung wheels, load on each | Codex | D1, G1 | L | yes |
| G3 | Braking and steering limited by grip | Codex | G2 | M | yes |
| G4 | Rotation and liftoff | Codex | D7, G3 | M | yes |
| G5 | Landing and crash rules, restart | Claude Code | G2 | M | yes |

- **G1:** no contact missed at 300 m/s descent, at any angle, onto flat, sloped and stepped surfaces (N08).
- **G2:** standing still for 10 minutes without drift or bounce; stable at 60 Hz at every weight.
- **G3:** braking force never exceeds friction times load (P05); full steering at 50 kt slides instead of turning on the spot.
- **G4:** speed is continuous through liftoff and touchdown (N03); liftoff needs no stick beyond trim (P06); roll and liftoff speed within 10% of published.
- **G5:** a table test of sink rate, bank, pitch, crab and gear (P04); the simulation starts again without old state (P08).

## v0.0.5 Terrain

| Id | Task | Lead | Depends on | Size | Linux |
| --- | --- | --- | --- | --- | --- |
| T1 | Decision record: generated world or real data | Claude Code + owner | | S | yes |
| T2 | Height function or data reader | Claude Code | T1 | M | yes |
| T3 | Tile tree, selection, meshes | Claude Code | T2 | L | yes |
| T4 | Surface query from the same triangles | Claude Code, reviewed by Codex | T3, G1 | M | yes |
| T5 | Background loading | Claude Code | T3, decision record on threads | L | logic yes |
| T6 | Drawing terrain and water | Claude Code | T3 | L | no |
| T7 | Render origin follows the aircraft | Claude Code | | M | logic yes |

- **T1:** states size, licences, how a fresh clone gets the data, and memory; the owner has accepted it.
- **T2:** if generated: 1,000 heights within 1 cm of `docs/reference/data/world_heights.csv`; if real: licence and checksums recorded.
- **T3:** neighbouring tiles share edges exactly; selection does not oscillate while circling.
- **T4:** picture and physics differ by less than 5 cm at 100,000 random points.
- **T5:** 30 minutes of low flight: no frame over 50 ms because of loading, memory levels off, thread sanitizer clean.
- **T6:** no cracks or holes in a recorded flight at 250 m/s and 150 m height.
- **T7:** no visible jitter 1,000 km from the start; re-anchoring changes no pixel by more than rounding, compared as pictures.

## v0.0.6 Airport

| Id | Task | Lead | Depends on | Size | Linux |
| --- | --- | --- | --- | --- | --- |
| A1 | Airport data format and one airport, with taxiways | Claude Code | T1 | M | yes |
| A2 | Buildings, signs, lights | Claude Code | A1 | L | no |
| A3 | Time of day: dawn, dusk, night | Claude Code | | M | sky model yes |
| A4 | Approach guidance: PAPI and glide path | Claude Code | A1 | S | yes |
| A5 | Engine, wind and ground sound | Claude Code | D5 | M | synthesis yes |
| A6 | Menu | Claude Code | R3 | M | no |

- **A1:** source and licence recorded; every stand connects to a runway, tested.
- **A2:** signs and markings checked against the published standard; 60 fps kept at the parking position.
- **A3:** sun position within 0.5° of published almanac values for ten times and places.
- **A4:** the lights change at the right angles within 0.05°.
- **A5:** no clicks at any throttle change; no allocation or file access in the audio callback; works without a device.
- **A6:** a new player starts a flight without the documentation, by keyboard and by mouse.

## v0.1.0 A complete circuit

| Id | Task | Lead | Depends on | Size | Linux |
| --- | --- | --- | --- | --- | --- |
| C1 | C172S model | Owner + Claude Code | F4 | L | no |
| C2 | Warnings, prompts and circuit guidance | Claude Code | R3, G5, A4 | M | logic yes |
| C3 | Tower and taxi guidance | Claude Code | A1, C2 | M | yes |
| C4 | Signed packages for macOS and Windows | Claude Code + owner | F2, F3, F4 | M | no |
| C5 | Automatic circuit as a test | Codex | G4, A1 | M | yes |
| C6 | One-hour session on each platform | Owner | all | S | no |

- **C1:** origin and licence recorded; within the triangle budget; every moving part named in `aircraft.cfg`.
- **C2:** the conditions in `docs/reference/GAMEPLAY.md` are a table test; three people new to the program finish a circuit.
- **C3:** routes from every stand; the tower holds a departure while the runway is occupied, tested.
- **C4:** installs on machines without developer tools and without security warnings. Certificates stay in the owner's hands, never in the repository.
- **C5:** a scripted pilot takes off, flies the pattern and lands in the C172S and the F-16C in CTest, in under 10 s.
- **C6:** no crash, no error in the log, steady memory.

## Who can start now

Codex: D1, D2, G1. Claude Code: R1, R2, R3, T7. None of these waits for another. D1 and G1 both touch `simulation/`; if G1 needs a new field in a
contract header, it waits for D1.
