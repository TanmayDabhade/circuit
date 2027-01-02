#pragma once

#include <chrono>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

namespace circuit::world {

/// Turns directions among the stars into ECEF. x points to the spring equinox of the date, z to the celestial
/// north pole. Coordinates for the year 2000 differ by 0.4 degrees in 2027, which nobody sees.
glm::dmat3 ecef_from_stars(std::chrono::sys_seconds utc);

/// Unit vector from the Earth's centre to the moon, in ECEF. Low-precision formulae of the Astronomical
/// Almanac, within about 0.3 degrees. From the ground the moon stands up to 1 degree lower, which is left
/// out.
glm::dvec3 ecef_direction_to_moon(std::chrono::sys_seconds utc);

/// Light of the moon above the air on a surface that faces it, in lux. Takes unit vectors to sun and moon.
double moon_illuminance_lux(const glm::dvec3& to_sun, const glm::dvec3& to_moon);

} // namespace circuit::world
