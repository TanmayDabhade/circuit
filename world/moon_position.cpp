#include "world/moon_position.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::world {
namespace {

double days_since_2000(std::chrono::sys_seconds utc) {
    using Days = std::chrono::duration<double, std::chrono::days::period>;
    constexpr std::chrono::sys_seconds kJ2000 =
        std::chrono::sys_days(std::chrono::January / 1 / 2000) + std::chrono::hours(12);
    return Days(utc - kJ2000).count();
}

} // namespace

glm::dmat3 ecef_from_stars(std::chrono::sys_seconds utc) {
    // Greenwich mean sidereal time, as in sun_position.cpp.
    const double turn = glm::radians(std::fmod(280.46062 + 360.98564737 * days_since_2000(utc), 360.0));
    return {{std::cos(turn), -std::sin(turn), 0.0}, {std::sin(turn), std::cos(turn), 0.0}, {0.0, 0.0, 1.0}};
}

glm::dvec3 ecef_direction_to_moon(std::chrono::sys_seconds utc) {
    const double centuries = days_since_2000(utc) / 36525.0;
    const auto wave = [centuries](double start_deg, double per_century_deg) {
        return std::sin(glm::radians(std::fmod(start_deg + per_century_deg * centuries, 360.0)));
    };
    // "Low-precision formulae for geocentric coordinates of the Moon", Astronomical Almanac, section D.
    // Degrees.
    const double longitude = glm::radians(std::fmod(218.32 + 481267.881 * centuries, 360.0) +
                                          6.29 * wave(135.0, 477198.87) - 1.27 * wave(259.3, -413335.36) +
                                          0.66 * wave(235.7, 890534.22) + 0.21 * wave(269.9, 954397.74) -
                                          0.19 * wave(357.5, 35999.05) - 0.11 * wave(186.5, 966404.03));
    const double latitude = glm::radians(5.13 * wave(93.3, 483202.02) + 0.28 * wave(228.2, 960400.89) -
                                         0.28 * wave(318.3, 6003.15) - 0.17 * wave(217.6, -407332.21));
    const double obliquity = glm::radians(23.439 - 0.013 * centuries);
    const glm::dvec3 ecliptic(std::cos(latitude) * std::cos(longitude),
                              std::cos(latitude) * std::sin(longitude), std::sin(latitude));
    return ecef_from_stars(utc) *
           glm::dvec3(ecliptic.x, ecliptic.y * std::cos(obliquity) - ecliptic.z * std::sin(obliquity),
                      ecliptic.y * std::sin(obliquity) + ecliptic.z * std::cos(obliquity));
}

double moon_illuminance_lux(const glm::dvec3& to_sun, const glm::dvec3& to_moon) {
    // The sun is so far away that it lights the moon from the same direction as the Earth. Degrees from full.
    const double from_full =
        180.0 - glm::degrees(std::acos(std::clamp(glm::dot(to_sun, to_moon), -1.0, 1.0)));
    // Allen's Astrophysical Quantities. Magnitude 0 is 2.1e-6 lux.
    const double magnitude = -12.73 + 0.026 * from_full + 4e-9 * std::pow(from_full, 4.0);
    return std::pow(10.0, -0.4 * (magnitude + 14.18));
}

} // namespace circuit::world
