# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/); versions follow semantic versioning.

## [Unreleased]

Version 0.0.1 is not tagged or released. It waits for validation on Windows.

## 0.0.1 (in validation)

### Added

- Native application for macOS with a resizable, high-DPI, fullscreen-capable window. The Windows build is prepared but
  has not been compiled or run.
- Physically based scene through Filament: computed clear sky and matching sunlight, haze, shadows, a marked 3,000 m
  runway and grass.
- The F-16C model, parked on its wheels, with stabilators, flaperons and rudder that follow the controls.
- Inspection camera with seven fixed views, orbit, zoom and pan; screenshots; three graphics presets.
- Versioned simulation contracts, WGS84 geodesy, a deterministic 60 Hz step with actuators, gravity and ground contact.
  There are no aerodynamics yet: the aircraft cannot fly.
- Checksum-verified data files, settings, log file, and a relocatable macOS package.
- Reference for porting flight dynamics: the old equations, aircraft data and 22 scenarios.
- Unit, rendering, window and damaged-installation tests; sanitizer presets; CI configuration (not yet run).

### Fixed

- The lettering on the right side of the F-16C's tail is no longer mirrored as it was in the original model.

### Known limitations

- Nothing has been built or run on Windows, with Vulkan, or on Apple Silicon. CI has never run.
- The macOS package is signed ad hoc and not notarized.
- Small stencils on the right side of the fuselage are upside down; gear and canopy do not move.
- Neither the code nor the F-16C model has a licence yet.
