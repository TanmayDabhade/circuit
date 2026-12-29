# 0005 PCF shadows and repeatable off-screen frames

**Status:** accepted, December 2026

**Context.** With Filament 1.82.0 the aircraft's shadow was missing or blurred on the ground.

**Findings.**

- The DPCF shadow type is deprecated and falls back to variance shadows, which lose shadows on surfaces that do not
  themselves cast any, such as the ground.
- The `stable` cascade option combined with `shadowFar` fits every cascade to a sphere of that radius, wasting resolution.
- Dithering is random per frame and can flip an anti-aliasing decision on an edge.

**Decision.** Use PCF shadows without `stable`. Turn dithering off when drawing off screen.

**Consequences.** Shadows are present and sharp, with a fixed softness rather than one that grows with distance. Off-screen
frames are bit-identical on the same machine, so tests can compare them. Recheck when upgrading Filament.
