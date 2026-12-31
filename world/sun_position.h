#pragma once

#include <chrono>
#include <glm/vec3.hpp>

namespace circuit::world {

/// Unit vector from the Earth's centre to the sun, in ECEF. Low-precision formulae of the Astronomical
/// Almanac: within 0.02 degrees from 1950 to 2050. The difference to a direction from the ground is below
/// 0.003 degrees. Refraction is left out; it lifts the sun by 0.5 degrees at the horizon and by less than 0.1
/// above 10 degrees.
glm::dvec3 ecef_direction_to_sun(std::chrono::sys_seconds utc);

} // namespace circuit::world
