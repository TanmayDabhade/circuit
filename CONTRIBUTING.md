# Contributing

`AGENTS.md` holds the rules. This page is the path from nothing to a reviewed change.

1. **Set up.** Follow `docs/engineering/BUILD_GUIDE.md`. `tools/dev test headless-debug` should pass in under a minute.
2. **Get a task.** It uses `docs/engineering/TASK_TEMPLATE.md` and names the paths you may change, the acceptance
   criteria and the reviewer.
3. **Work in your own worktree.**
   ```sh
   git worktree add ../circuit-flight-model -b feat/flight-model
   ```
   To avoid downloading and building Filament again, share the dependency cache: add
   `-DCIRCUIT_DEPS_DIR=/path/to/Circuit/.deps` when configuring. It is locked against simultaneous use.
4. **Write the failing test, then the code.** Commit in small steps with Conventional Commit messages.
5. **Check it.**
   ```sh
   tools/dev check-format
   tools/dev lint
   tools/dev test headless-sanitize
   tools/dev test macos-debug
   ```
6. **Open a pull request** and fill in the template honestly, including what you could not test. The owner merges.

Two contributors never edit the same contract, dependency manifest or top-level build file at once. If your task needs
one that is taken, agree on the contract first, land it alone, and build on it.
