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
| 3 Build | macOS Apple Silicon | Requires manual verification | Cross-compiled on an Intel Mac and built in CI; never run on a real machine |
| 3 Build | Windows build and tools/dev.cmd | Requires manual verification | CI compiles it and runs the tests without graphics; tools/dev.cmd and a real PC not tried |
| 3 Build | GitHub Actions | Requires manual verification | Written; YAML parses; never triggered |
| 4 Engine core | Window, input, timing, logging, resources, errors | Completed | test_core, test_game, test_window |
| 5 Rendering | Filament on Metal: sky, light, shadows, materials | Completed | test_rendering; screenshots viewed |
| 5 Rendering | Vulkan on Windows | Requires manual verification | Never run |
| 6 F-16C | Load, place, pose control surfaces | Completed | All seven views and a control deflection viewed |
| 6 F-16C | Tail lettering readable on both sides | Completed | tools/fix_f16c_lettering.py; both sides viewed; regression test |
| 6 F-16C | Upside-down stencils on the right of the fuselage | Completed | tools/fix_f16c_lettering.py; drawn from all sides and viewed |
| 7 Simulation contracts | Contracts, tests, specification, Codex handoff | Completed | headless suites, also under ASan and UBSan; old model and scenarios in the repository |
| 8 Packaging | macOS package runs relocated | Completed | See the last section |
| 8 Packaging | Launch by double-click in Finder | Requires manual verification | Not tried |
| 8 Packaging | Developer ID signature and notarization | Pending | Needs the owner's Apple account |
| 8 Packaging | Windows package | Requires manual verification | Rules written; produced only by CI |
| 8 Packaging | Release workflow and download page | Requires manual verification | Workflow and page written; the page tried in Chromium as Mac, Windows, Linux and phone; nothing published yet |
| 9 Validation | Tests, sanitizers, lint, format, damaged installs | Completed | See the last section |
| 10 Documentation | README, roadmap, tracker, decisions | Completed | docs/ |
| 11 Cloud development | Linux headless build, tests, format, lint | Completed | Ubuntu 24.04 container, GCC 13.3, from a clean clone with tools/setup_cloud.sh |
| 11 Cloud development | Knowledge from the old simulator in the repository | Completed | docs/reference, docs/specifications/VALIDATION.md; derived data reproduced by tools/reference |
| 11 Cloud development | No dependence on local folders | Completed | Searched; the F-16C file was reproduced from the public download |
| 11 Cloud development | Cloud guide, ownership, backlog, pull request template | Completed | docs/engineering, .github |
| 11 Cloud development | Package check script | Completed | tools/check_package.sh, run on macOS |
| 11 Cloud development | CI: Linux jobs, package check, reference data check | Pending | The workflow covers macOS and Windows only |
| 11 Cloud development | Publication | Requires manual verification | Repository is public; `LICENSE` reserves all rights; model markings need the owner's decision |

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
| Linux container, Ubuntu 24.04, GCC 13.3 | `tools/setup_cloud.sh` in 2 min 5 s; `headless-debug` and `headless-sanitize` 38 of 38 each; format and lint clean |
| `tools/check_package.sh` | Passed on the macOS package |
| Derived reference data | Scenarios and performance figures regenerated without a difference |
