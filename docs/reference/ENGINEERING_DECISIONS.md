# Assessments, decisions and lessons

Two independent assessments of the Rust simulator were written in December 2026, one by Claude Code and one by Codex. Neither ran the
program. This is what still matters from them.

## What they recommended, and what was decided

| Subject | Both assessments | Decision by the owner |
| --- | --- | --- |
| Language and engine | Stay with Rust, keep Bevy as a replaceable shell. No measurement showed Bevy to be the bottleneck, and a rewrite was estimated at 1,200 to 2,400 hours to parity | **Native C++20** (`docs/decisions/0001-native-cpp.md`). The aim changed: a realistic native simulator without an engine editor |
| Repository | Keep the old one | A new one; the old stays as history |
| Simulation | Free of the engine, fixed step, 64-bit | Adopted, and enforced by a test |
| Rendering, if C++ | Codex's paper design: Dawn/WebGPU, or test Filament first | Filament (`0002`, `0003`) |

The recommendation against a rewrite is recorded on purpose. Its main warning stands: a rewrite can fail to catch up with the working
game. The answer is small milestones that each run.

## Preserve

1. Double-precision positions, fixed steps, aircraft described by data.
2. The text-defined world and its airfield levelling (`WORLD_GENERATION.md`).
3. The whole loop: start, taxi, tower, flight, landing, score (`GAMEPLAY.md`).
4. The small protocol and its smoothing (`NETWORKING.md`).
5. Sound synthesised from flight state, without recordings.

## Lessons

- **Unmerged work is lost work.** Windows packaging was solved on a branch and stayed broken on `main` for months. Merge small and often.
- **Pull requests stacked on branches can merge into the wrong place.** Target `main`.
- **A test can lock in a mistake.** The DA40 climb test passed at 48% above the published figure. Say whether a test protects behaviour or truth.
- **One tuned constant hides physics.** Propeller efficiency fitted to top speed made climb and takeoff wrong together.
- **Check the caller before blaming the engine.** A slow frame came from filtering an unchanging sky again.
- **Shared state grows quietly.** One `Game` struct reached about 35 fields. Circuit has no such object; keep it so.
- **Development paths break shipping.** The old packages looked for files in the source folder. Circuit's package check runs from elsewhere.
- **Pure functions attract tests.** The best-tested files were those without I/O.
- **An independent re-implementation is a cheap audit.** It found the light-aircraft errors.

## Measuring performance

Same machine, fixed camera path, fixed resolution, one change at a time. Warm up for 30 s, record 120 s, five paired runs alternating before
and after. Report p50, p95, p99 and the count of frames over 33 and 50 ms, not only the mean. Look into p95 growth above 5%. A faster mean
with missing terrain is a failure. Budgets are in `docs/engineering/PERFORMANCE.md`.
