# 0004 Frames, units and time

**Status:** accepted, December 2026. Specification: `docs/specifications/SIMULATION_CONTRACTS.md`

**Decision.** Positions are WGS84 ECEF in double-precision metres. Local and body frames use +X right/east, +Y up, -Z
forward/north, the same axes as the renderer and glTF cameras. Angles are radians, everything is SI. Time is a count of
1/60 s steps. Integration is semi-implicit Euler.

**Why.**

- ECEF has no poles or date line and suits worldwide flight. The old simulator used it, so positions can be compared.
- Aerospace convention (north-east-down, forward-right-down) would need an axis swap at every boundary with rendering. The
  cost is that body yaw and roll rates have the opposite sign from cockpit convention. `pilot_rates()` converts, and tests
  pin the signs.
- Counting steps gives identical time on every machine. Summing 1/60 drifts.
- Semi-implicit Euler is what the old simulator used and is stable for oscillations. Its error is known: a free fall of
  duration T is g·T·h/2 too long, 0.82 m after 10 s. A higher-order method can replace it behind the same interface.

**Consequences.** Velocity is relative to the rotating Earth, and Coriolis and centrifugal effects are ignored, as before.
At 250 m/s the Coriolis acceleration is at most 0.036 m/s². Revisit if long-range navigation is simulated.
