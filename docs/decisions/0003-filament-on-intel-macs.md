# 0003 Filament is built from source on Intel Macs

**Status:** accepted, December 2026

**Context.** The development Mac has an Intel processor. Google's macOS package for Filament 1.82.0 contains arm64 only, in
every library and in the material compiler. The source still supports x86-64.

**Options.**

1. Build Filament from its source release on Intel Macs.
2. Use an older Filament whose package had Intel libraries. All platforms would have to stay on it, because compiled
   materials are tied to the version.
3. Change renderer (Dawn, bgfx). The incompatibility is in packaging, not in Filament, so this solves nothing.

**Decision.** Option 1. `tools/bootstrap_filament_macos.sh` builds the same version with Metal only and installs it in the layout
of the official package. Apple Silicon Macs and Windows use the official packages.

Found on the way: the build must keep upstream's macOS 11.0 deployment target. With a newer one, Metal functions
deprecated in macOS 13 become errors, because Filament compiles its Metal code with `-Werror`.

**Consequences.** One long build per Intel Mac. The Intel and arm64 packages come from different compilers, so both need testing;
only Intel has been. Apple's support for Intel is ending; when the development machine changes, delete the script and
this exception.
