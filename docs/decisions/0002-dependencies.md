# 0002 Pinned upstream releases instead of a package manager

**Status:** accepted, December 2026

| Dependency | Version | Used for | Licence |
| --- | --- | --- | --- |
| SDL | 3.4.22 | window, input, PNG | zlib |
| Filament | 1.82.0 | rendering, glTF, material compiler | Apache-2.0 |
| glm | 1.0.3 | mathematics | MIT |
| Catch2 | 3.16.1 | tests only | BSL-1.0 |
| clang-format, clang-tidy | 23.1.8 | developer tools only | Apache-2.0 with LLVM exception |

**Context.** Filament's material files only load in the exact version that compiled them, so library and compiler must match
on every platform. vcpkg was considered: it was not installed, would be another tool to bootstrap, and leaves the choice
of Filament version and build options to a third party.

**Decision.** Download official release archives, verify their SHA-256, and keep them in `.deps/` inside the repository.
`circuit_fetch()` in `cmake/Dependencies.cmake` does this once under a file lock.

CMake's FetchContent was tried first. It unpacks archives again for each preset into the shared folder, which broke two
presets being configured at the same time and made the others rebuild.

**Consequences.** Builds are repeatable and need no installed libraries. Upgrades are manual: change version and hash together,
rebuild on all platforms, look at the pictures. Security fixes must be watched for by hand.
