# Implementation progress, v0.0.1

Updated 2026-12-29. The same data is in `IMPLEMENTATION_PROGRESS.json`.
Status: Pending, In progress, Completed, Blocked, Requires manual verification.

| Phase | Task | Status | Evidence or gap |
| --- | --- | --- | --- |
| 0 Investigation | Reference and environment investigation | Completed | BUILD_GUIDE.md, CODEX_HANDOFF.md |
| 1 Repository | Structure, dotfiles, module directories | Completed | tree |
| 1 Repository | Foundation commit | Completed | Approved by the owner; no tag |
| 2 Agreement and guides | AGENTS.md, CLAUDE.md, guides, templates | Completed | docs/engineering |
| 3 Build | macOS Intel, all presets | Completed | Five presets built without errors |
| 3 Build | Developer commands | Completed | tools/dev |
| 3 Build | macOS Apple Silicon | Requires manual verification | Never built |
| 3 Build | Windows build and tools/dev.cmd | Requires manual verification | Never run. Configuration reviewed by reading: library names, runtime choice, path lengths, includes |
| 3 Build | GitHub Actions | Requires manual verification | Written; YAML parses; never triggered |
| 4 Engine core | Window, input, timing, logging, resources, errors | Completed | test_core, test_game, test_window |
| 5 Rendering | Filament on Metal: sky, light, shadows, materials | Completed | test_rendering; screenshots viewed |
| 5 Rendering | Vulkan on Windows | Requires manual verification | Never run |
| 6 F-16C | Load, place, pose control surfaces | Completed | All seven views and a control deflection viewed |
| 6 F-16C | Tail lettering readable on both sides | Completed | tools/fix_f16c_tail_lettering.py; both sides viewed; regression test |
| 6 F-16C | Upside-down stencils on the right of the fuselage | Pending | Defect in the model; v0.0.2 |
| 7 Simulation contracts | Contracts, tests, specification, Codex handoff | Completed | headless suites, also under ASan and UBSan; old model and scenarios in the repository |
| 8 Packaging | macOS package runs relocated | Completed | See the last section |
| 8 Packaging | Launch by double-click in Finder | Requires manual verification | Not tried |
| 8 Packaging | Developer ID signature and notarization | Pending | Needs the owner's Apple account |
| 8 Packaging | Windows package | Requires manual verification | Rules written; never run |
| 9 Validation | Tests, sanitizers, lint, format, damaged installs | Completed | See the last section |
| 10 Documentation | README, roadmap, tracker, decisions | Completed | docs/ |

## Verification on 2026-12-29

Machine: Intel Mac described in `BUILD_GUIDE.md`, against the final code. "Drawing" means the `graphics` and `window` labels.

| Check | Result |
| --- | --- |
| `headless-debug`, `headless-release`, `headless-sanitize` | 38 of 38 each |
| `macos-debug` | 42 of 42 logic, 8 of 8 drawing |
| `macos-release` | 42 of 42 logic, 8 of 8 drawing |
| `macos-sanitize` | 42 of 42 logic, 8 of 8 drawing |
| `tools/dev check-format`, `tools/dev lint` | no findings |
| Package | Checksum and ad-hoc signature valid; only system libraries; no personal paths in it |
| Relocated package | Drew the same picture as the build tree, bit for bit, with an empty environment and with the desktop folder and network blocked |
| Relocated package with one altered texture | Refused to start, exit code 1 |
