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
/// Two square blocks side by side, of the F-22A.
void add_slab_throttles(SolidBuilder& solid, double apart_m);
/// Two metal barrels across the way they move, end to end, of the F/A-18C.
void add_barrel_throttles(SolidBuilder& solid, double apart_m);
/// The throttle of the F-35: a broad hull under the palm that slides on a rail, with a horn for the thumb at
/// its inner front. The origin is in the slot, at the height of the rail.
void add_sliding_throttle(SolidBuilder& solid);
/// The stick of the F-35: a slim shaft and a large square head with its switches on the flat rear face.
void add_square_stick_grip(SolidBuilder& solid);

} // namespace circuit::game
