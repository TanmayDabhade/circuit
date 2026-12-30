# 0007 Worker threads build terrain

**Status:** accepted, December 2026, under the owner's request to carry on with the terrain tasks

**Context.** A terrain tile takes about 2 ms to compute. Low flight needs several new ones a second, and hundreds after a jump, so
the main thread cannot build them without missing frames. The engineering agreement allows a new thread only with this record.

**Decision.** `world/TerrainStreamer` owns one to three worker threads, leaving a core each for the main thread and Filament.

| Question | Answer |
| --- | --- |
| What do they do | Call `build_tile`, a pure function of the constant `TerrainFunction` and a key. Nothing else |
| What is shared | A list of keys to build, a list of finished tiles, the keys in progress. One mutex guards all three |
| Who owns a tile | The worker until it is in the finished list; then the streamer; then the caller, by move |
| Do they touch the renderer, SDL, files or the simulation | No. The main thread hands meshes to Filament |
| How long does the main thread wait | For the mutex, held only to move pointers and swap a list; never for a tile, except in `load_all()` at the start |
| How do they stop | The destructor sets a flag, wakes them and joins. Each finishes at most the one tile it is on |
| Failure | Building has no expected failure. Running out of memory ends the program, as elsewhere |

**The simulation stays on the main thread and deterministic.** `TerrainSurface` computes the ground under the wheels itself and
never asks what is loaded, so the timing of the workers cannot change a flight. Pictures can depend on it; off screen, `load_all()`
removes that.

**Alternatives.** Building within a time budget on the main thread: simpler, but a slow machine would then show coarse ground for
seconds. `std::async`: no control over how many run or in what order. `std::jthread`: not in the library of the oldest supported Xcode.
