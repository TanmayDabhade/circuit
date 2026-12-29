# Working with several agents

Claude Code and Codex work in this repository at the same time, each with the owner as reviewer of last resort. Both
follow `AGENTS.md`; Claude Code reads it through `CLAUDE.md`.

## Dividing work

| Area | Lead | Paths |
| --- | --- | --- |
| Engine, rendering, platform, assets, packaging, build | Claude Code | `engine/ game/ world/ shaders/ assets/ cmake/ tools/ .github/` |
| Flight dynamics, engines, ground handling, atmosphere, numerical tests | Codex | `simulation/*.cpp` and new files there, `tests/test_simulation*.cpp`, `tests/fixtures/` |
| Contracts between the two | agreed first, one writer | existing `simulation/*.h`, `aircraft/aircraft_definition.*`, `docs/specifications/` |
| Aircraft data | whoever owns the keys | `aircraft.cfg`: physics keys Codex, `model.*` and `surface.*` Claude Code |

Work that crosses the line is split: for example, Codex supplies the atmosphere function, Claude Code calls it from `game/`.

The lead is a default. A task's list of allowed paths is what counts.

## Worktrees

```sh
git worktree add ../circuit-<task> -b feat/<task>
cd ../circuit-<task>
cmake --preset headless-debug -DCIRCUIT_DEPS_DIR=/path/to/Circuit/.deps
```

- One agent per worktree, one branch per task. Never edit another agent's worktree.
- The shared dependency folder is safe: fetching is locked, and nothing in it is modified afterwards.
- Remove your own worktree when the branch is merged: `git worktree remove ../circuit-<task>`.

## A task from start to finish

1. The owner or lead fills in `TASK_TEMPLATE.md`: base commit, allowed paths, acceptance criteria, stop condition.
2. The agent restates the criteria as tests and makes them fail.
3. It implements, runs the checks in `CONTRIBUTING.md`, and opens a pull request.
4. The other agent or the owner reviews with `REVIEW_TEMPLATE.md`, reproducing at least one claim independently.
5. If the work continues elsewhere, `HANDOFF_TEMPLATE.md` records the state, including what failed.

## Changing a contract

Contracts are where parallel work breaks. The change goes in alone, before the work that needs it: header,
specification, tests and `kContractVersion` in one pull request reviewed by the other side. Then both rebase.

## Evidence

A claim comes with the command and its result. "Should work on Windows" is written as "not tested on Windows".
Predictions, measurements and copied numbers are labelled as what they are.
