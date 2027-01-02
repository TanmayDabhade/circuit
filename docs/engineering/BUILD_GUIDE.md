# Build guide

## What you need

| | macOS 13.3+ | Windows 10+ x64 |
| --- | --- | --- |
| Compiler | Xcode 15 or its command line tools | Visual Studio 2022, "Desktop development with C++" |
| CMake 3.25+, Ninja | `brew install cmake ninja` | included with that Visual Studio workload |
| Disk | 1 GB; Intel Macs 5 GB while building Filament | 5 GB (the Filament package is 874 MB to download) |

Python 3 is used only by the format and lint commands. Everything else is fetched into `.deps/`, pinned by SHA-256;
nothing is installed system-wide. Players need none of this.

## macOS

```sh
tools/dev setup      # once
tools/dev run        # build and start (Release; `tools/dev run macos-debug` for debugging, much slower)
tools/dev test
tools/dev package    # Release, writes dist/Circuit-0.0.1-macos-<arch>.zip
```

On an Intel Mac, `setup` compiles Filament from source because Google publishes arm64 libraries only
(`docs/decisions/0003-filament-on-intel-macs.md`). Allow 10 to 30 minutes. It resumes if interrupted.
`CIRCUIT_JOBS=4 tools/dev setup` keeps the machine responsive.

## Windows

**Compiled only in CI; not yet tried on a real machine.** In "x64 Native Tools Command Prompt for VS 2022":

```bat
tools\dev.cmd build
tools\dev.cmd test
tools\dev.cmd run
tools\dev.cmd package
```

The first run needs a graphics driver with Vulkan support.

Unpack or clone into a short path such as `C:\src\circuit`: the longest file below `.deps` adds about 170 characters, and some
tools stop at 260.

## Linux: simulation and tests only

There is no Linux application, but simulation, aircraft data, world, core and game logic build and pass their tests, without SDL,
Filament, a GPU or a display. This is what cloud agents use.

```sh
tools/setup_cloud.sh               # installs a compiler, CMake and Ninja with apt if missing, fetches everything, builds
tools/dev test                     # headless-debug
tools/dev test headless-sanitize
```

Needs a compiler and standard library with `<format>`. Tested with GCC 13.3 on Ubuntu 24.04; Clang on Linux was not tried.

## Presets

`cmake --preset <name>`, `cmake --build --preset <name>`, `ctest --preset <name>`; output goes to `build/<name>`.

| Preset | Purpose |
| --- | --- |
| `headless-debug`, `headless-release` | Simulation, logic and tests. No SDL or Filament; works before `setup` |
| `headless-sanitize` | The same under AddressSanitizer and UndefinedBehaviorSanitizer |
| `macos-debug`, `macos-release`, `macos-relwithdebinfo` | The application; the last is for profiling |
| `macos-sanitize` | The application under the sanitizers |
| `windows-debug`, `windows-release`, `windows-relwithdebinfo` | The application on Windows |

`compile_commands.json` is written to each build folder; point your editor at `build/macos-debug`.

| CMake option | Default | Effect |
| --- | --- | --- |
| `CIRCUIT_BUILD_APP` | ON | OFF leaves out SDL, Filament and the application |
| `CIRCUIT_BUILD_TESTS` | ON | |
| `CIRCUIT_WARNINGS_AS_ERRORS` | OFF (ON in headless presets) | |
| `CIRCUIT_SANITIZE` | OFF | |
| `CIRCUIT_VERSION` | 0.0.1 | Version of the program and its packages; the release workflow sets it |
| `CIRCUIT_DEPS_DIR` | `.deps` | Share one download cache between worktrees |

## Data files

The build compiles `shaders/*.mat` with Filament's `matc`, copies `assets/`, the shaders and licences next to the
executable (macOS: into `Circuit.app/Contents/Resources`) and writes `manifest.txt` with a checksum for each file. The
application verifies all of them at startup. A development build therefore has the same layout as an installed one.

## Packages

- **macOS:** `Circuit.app` with an ad-hoc signature. It runs on the Mac that built it. On another Mac, Gatekeeper blocks a
  downloaded copy until the project has a Developer ID signature and notarization. One package per architecture.
- **Windows:** a `Circuit/` folder with `Circuit.exe`, `assets/`, `shaders/`, `licenses/`. SDL, Filament and the C++ runtime are linked
  statically, so there are no DLLs to ship. Unsigned, so SmartScreen will warn.

## Publishing a version

Only the project owner does this. Once, before the first version: on GitHub, Settings, Pages, Source: **GitHub Actions**.

Then for each version: Actions, **Release**, Run workflow, on `main`, with a new number such as `0.1.0`. The workflow
([0011](../decisions/0011-downloads.md)):

1. checks the number, the branch and the Pages setting;
2. builds and tests on Apple silicon, Intel and Windows, and checks each package as a player would get it;
3. joins the two Mac packages into one (`tools/join_macos_packages.sh`) and checks that again;
4. creates the tag and the release with `Circuit-<version>-macos.zip`, `Circuit-<version>-windows-x64.zip` and their checksums;
5. publishes the page in `website/`, filled in by `tools/make_website.py`, at https://tanmaydabhade.github.io/circuit/.

If a step before the fourth fails, nothing is published. If only the page fails, rerun the failed job. A pull request that changes
any of these files runs steps 2 and 3 and publishes nothing; the page is then in the artifact `github-pages`.

The first run on a branch compiles Filament for Intel Macs, which takes long. To see the page without GitHub, give the script any two files:

```sh
tools/make_website.py 0.1.0 mac.zip windows.zip /tmp/page && open /tmp/page/index.html
```

## Environment in which v0.0.1 was verified

MacBook Pro, Intel i9-9880H, 16 GB, AMD Radeon Pro 5500M, macOS 26.6.2, Xcode 26.5 (Apple clang 21), CMake 4.5.1,
Ninja 1.13.2, clang-format and clang-tidy 23.1.8.

## When something fails

| Symptom | Cause and remedy |
| --- | --- |
| "The graphical application supports macOS and Windows only" | On Linux use a `headless-` preset |
| "Filament is not built for this Intel Mac yet" | Run `tools/dev setup` |
| Checksum mismatch while fetching | A damaged or altered download. Delete the file in `.deps/downloads` and retry |
| "is not a material for this version and platform" | Materials from another Filament version. Rebuild; do not copy shaders between builds |
| "Data file is damaged" or "missing" at startup | Someone edited the files in the bundle. Rebuild, or reinstall |
| Everything recompiles after changing a preset | Expected; each preset has its own folder |
