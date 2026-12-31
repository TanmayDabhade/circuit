#pragma once

#include "world/terrain_function.h"

#include <glm/trigonometric.hpp>

/// Halden Air Base, as in assets/world/airfields.txt, for tests that need an airport but no terrain.
inline circuit::world::Airfield halden() {
    return {"BHAL", "Halden Air Base", {440.0, 414.0}, 45.0, glm::radians(90.0), 3000.0, 16, 1};
}
