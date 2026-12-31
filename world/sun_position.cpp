#include "world/sun_position.h"

#include <cmath>
#include <glm/trigonometric.hpp>

namespace circuit::world {

glm::dvec3 ecef_direction_to_sun(std::chrono::sys_seconds utc) {
    using Days = std::chrono::duration<double, std::chrono::days::period>;
    constexpr std::chrono::sys_seconds kJ2000 =
        std::chrono::sys_days(std::chrono::January / 1 / 2000) + std::chrono::hours(12);
    const double days = Days(utc - kJ2000).count();

    // "Approximate solar coordinates", Astronomical Almanac, section C. Degrees.
    const double mean_longitude = 280.460 + 0.9856474 * days;
    const double mean_anomaly = glm::radians(357.528 + 0.9856003 * days);
    const double longitude =
        glm::radians(mean_longitude + 1.915 * std::sin(mean_anomaly) + 0.020 * std::sin(2.0 * mean_anomaly));
    const double obliquity = glm::radians(23.439 - 0.0000004 * days);
    // Greenwich mean sidereal time: how far the Earth has turned under the stars.
    const double turn = glm::radians(std::fmod(280.46062 + 360.98564737 * days, 360.0));

    const double x = std::cos(longitude);
    const double y = std::cos(obliquity) * std::sin(longitude);
    const double z = std::sin(obliquity) * std::sin(longitude);
    return {x * std::cos(turn) + y * std::sin(turn), y * std::cos(turn) - x * std::sin(turn), z};
}

} // namespace circuit::world
