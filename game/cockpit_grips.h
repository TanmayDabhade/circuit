#pragma once

#include "game/solid_builder.h"

#include <glm/vec3.hpp>

namespace circuit::game {

// What the pilot's hands hold, after pictures of the real grips: docs/reference/F16C_COCKPIT.md. Each is
// built in the frame that the builder has, x to the right, y up, z to the rear.

/// From the foot of the grip at the origin, for a right hand.
void add_stick_grip(SolidBuilder& solid);
/// The single throttle of the F-16C: a grip that lies across its arm, with the knobs under thumb and fingers
/// at its inner end. The arm stands on the origin.
void add_single_throttle(SolidBuilder& solid);
/// One handle for each engine. `apart_m` is from the middle of one to the middle of the other; the origin is
/// between their feet.
void add_twin_throttles(SolidBuilder& solid, double apart_m);

} // namespace circuit::game
