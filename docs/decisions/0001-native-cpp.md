# 0001 Native C++ application, no engine editor

**Status:** accepted by the project owner, December 2026

**Context.** The previous simulator was written in Rust with Bevy. Two assessments of it
advised staying with Rust; `docs/reference/ENGINEERING_DECISIONS.md` records them and why the aim changed.
The owner wants a native desktop simulator with a renderer capable of realistic daylight scenes, developed mostly through
text by several agents in parallel.

**Decision.** An independent C++20 repository with CMake, SDL3 and Filament, for macOS and Windows. No Unreal, no Unity, no
visual editor. The Rust project remains as a read-only behavioural reference; nothing here depends on Rust or Cargo.

**Consequences.** Everything is reviewable as text and buildable from a command line. In return the project writes what an
engine would supply: scene assembly, terrain streaming, user interface, audio. Behaviour must be ported deliberately,
with regression scenarios, because no code carries over.
