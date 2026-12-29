# Working with several agents

Claude Code and Codex work in this repository at the same time, each with the owner as reviewer of last resort. Both
follow `AGENTS.md`; Claude Code reads it through `CLAUDE.md`.

## Dividing work

`MODULE_OWNERSHIP.md` says who leads which paths, and `BACKLOG.md` lists tasks ready to assign. Work that crosses the line is split: for
example, Codex supplies the atmosphere function, Claude Code calls it from `game/`. A task's list of allowed paths is what counts.

## Where work happens

GitHub is the only meeting point. Each agent has its own clone, in the cloud or on a computer, and one branch for each task. What is not
pushed does not exist for the others: no agent can see another's files, conversation or build. `CLOUD_DEVELOPMENT.md` describes the
cloud environments. On one computer, use a worktree for each branch.

## A task from start to finish

1. The owner picks a task from `BACKLOG.md` and fills in `TASK_TEMPLATE.md`: base commit, allowed paths, acceptance criteria, stop condition.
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
