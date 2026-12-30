#pragma once

#include "simulation/environment_state.h"

namespace circuit::simulation {

/// Dry ISA at geopotential height, clamped to [0, 20000] m. Wind is zero.
EnvironmentState standard_atmosphere(double height_m);

} // namespace circuit::simulation
