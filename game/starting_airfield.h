#pragma once

#include "world/airport_layout.h"

#include <glm/trigonometric.hpp>

namespace circuit::game {

/// Where every flight starts: Halden Air Base, as in assets/world/airfields.txt.
inline world::Airfield starting_airfield() {
    return {"BHAL", "Halden Air Base", {440.0, 414.0}, 45.0, glm::radians(90.0), 3000.0, 16, 1};
}

} // namespace circuit::game
