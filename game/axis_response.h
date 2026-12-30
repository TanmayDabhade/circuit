#pragma once

#include <algorithm>
#include <cmath>

namespace circuit::game {

/// Sticks rest a few percent away from zero, differently each time.
inline constexpr double kStickDeadZone = 0.08;
/// How much of the response is cubic. Half the travel then gives about a third of the deflection.
inline constexpr double kStickCurve = 0.5;

/// Deflection for a stick position. Zero inside the dead zone and continuous at its edge, finer around the
/// middle, full at the stop and never beyond. Anything that is not a number is the middle.
inline double axis_response(double position, double dead_zone = kStickDeadZone, double curve = kStickCurve) {
    if (!std::isfinite(position)) {
        return 0.0;
    }
    const double travel = std::clamp((std::abs(position) - dead_zone) / (1.0 - dead_zone), 0.0, 1.0);
    return std::copysign((1.0 - curve) * travel + curve * travel * travel * travel, position);
}

} // namespace circuit::game
