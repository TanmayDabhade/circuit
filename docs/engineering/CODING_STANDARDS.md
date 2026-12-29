# Coding standards

`.clang-format`, `.clang-tidy` and `.editorconfig` decide layout and most naming. This page covers what tools cannot.

## Names and units

| Thing | Style | Example |
| --- | --- | --- |
| Type | PascalCase | `AircraftState` |
| Function, variable, member | snake_case | `body_from_model` |
| Private member | trailing underscore | `accumulated_` |
| Constant, enumerator | k + PascalCase | `kStepSeconds`, `SurfaceKind::kRunway` |
| Namespace | lowercase | `circuit::simulation` |
| File | snake_case | `key_value_file.cpp` |

Suffixes: `_m`, `_m_s`, `_m_s2`, `_rad`, `_rad_s`, `_kg`, `_kg_s`, `_n`, `_pa`, `_k`, `_s`, `_hz`, `_px`. `_deg` and `_kt` appear only in data
files and where text is shown to people. A normalized quantity has its range in the comment: `///< [-1, 1]`.

Transforms are named destination first, so neighbours cancel: `render_from_body * body_from_model`.

## Interfaces

- Headers include what they use and can be included alone. No `using namespace` in a header.
- Prefer a function to a class, and a struct of plain data to a class with accessors, when there is no invariant.
- Validate where data enters (files, input devices, network). Inside, state the precondition and rely on it.
- Pass snapshots by value across subsystem boundaries so nobody holds a reference into live state.
- Virtual functions need two real implementations or a dependency that must not exist. `SurfaceQuery` is the latter.

## Errors

```cpp
const auto definition = aircraft::load_aircraft_definition(path);
if (!definition) {
    return definition.error(); // Already says which file and which key.
}
```

Messages tell the reader what to do next and name the file, key or option. A missing asset is an error, never a cube.

## Memory and lifetime

- `std::unique_ptr` with a deleter wraps every C or Filament handle; see `engine/rendering/filament_ptr.h`.
- In `Renderer::Impl`, member order is destruction order in reverse. Put a new member below everything it uses.
- No allocation, logging, locking or file access inside `AircraftSimulation::step`.

## Numbers

- Simulation code uses `double`. A `float` there needs a reason in a comment.
- Never compare times by summing `1.0 / 60.0`; use the tick.
- Guard divisions that can reach zero (speed, distance, cosine of latitude) and test the guarded case.
- `-ffp-contract=off` is set so that arm64 and x86-64 agree more closely. Library functions such as `sin` may still
  differ in the last bit between platforms, so cross-platform comparisons use tolerances.

## Third-party headers

Include Filament or SDL only in `.cpp` files under `engine/`. Filament is built without RTTI: do not derive from its
polymorphic classes. `glm` constructs quaternions as (w, x, y, z).
