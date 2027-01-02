#include "game/weather.h"

#include "simulation/simulation_clock.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/trigonometric.hpp>
#include <numbers>

namespace circuit::game {
namespace {

constexpr double kFoot = 0.3048;
constexpr double kKnot = 1852.0 / 3600.0;
constexpr double kMeasuredAtM = 10.0;

} // namespace

double speed_m_s(WindStrength strength) {
    // Beaufort 3, 4 and 6. A crosswind of 25 knots is about what the handbooks of fighters allow for.
    switch (strength) {
    case WindStrength::kCalm:
        break;
    case WindStrength::kLight:
        return 7.0 * kKnot;
    case WindStrength::kModerate:
        return 15.0 * kKnot;
    case WindStrength::kStrong:
        return 25.0 * kKnot;
    }
    return 0.0;
}

Turbulence turbulence(double wind_m_s, double above_ground_m, double rough_air_m_s) {
    // MIL-F-8785C, 3.7.2: up to 1000 ft with the wind at 20 ft, which is taken to be the one at 10 m. Above,
    // the standard has tables of chances instead; the fading out up to 10,000 ft is estimated, and the 1750
    // ft are its scale for medium heights.
    const double height_ft = std::clamp(above_ground_m / kFoot, 10.0, 1000.0);
    const double shape = 0.177 + 0.000823 * height_ft;
    const double aloft = std::clamp((above_ground_m / kFoot - 1000.0) / 9000.0, 0.0, 1.0);
    const double up_m_s = 0.1 * wind_m_s;
    const double level_m_s = up_m_s / std::pow(shape, 0.4);
    const double near_ground = std::clamp(above_ground_m / 5.0, 0.0, 1.0); // No air goes through it.
    Turbulence air;
    air.level_m_s = std::hypot(level_m_s * (1.0 - aloft), rough_air_m_s);
    air.up_m_s = near_ground * std::hypot(up_m_s * (1.0 - aloft), rough_air_m_s);
    air.level_scale_m = std::lerp(height_ft / std::pow(shape, 1.2), 1750.0, aloft) * kFoot;
    air.up_scale_m = std::lerp(height_ft, 1750.0, aloft) * kFoot;
    return air;
}

Wind::Wind(WindStrength strength, double from_rad, double rough_air_m_s)
    : speed_m_s_(speed_m_s(strength)), from_rad_(from_rad), rough_air_m_s_(rough_air_m_s) {}

glm::dvec3 Wind::mean_m_s(double above_ground_m) const {
    // The power law with the usual exponent for open land.
    const double grown = std::pow(std::clamp(above_ground_m, 2.0, 600.0) / kMeasuredAtM, 1.0 / 7.0);
    return speed_m_s_ * grown * glm::dvec3(-std::sin(from_rad_), 0.0, std::cos(from_rad_));
}

double Wind::random() {
    // Twelve numbers from -0.5 to 0.5 add up to nearly a bell curve of width 1. std::normal_distribution
    // differs from one standard library to the next.
    double sum = 0.0;
    for (int i = 0; i < 12; ++i) {
        random_ ^= random_ << 13U; // Marsaglia's xorshift.
        random_ ^= random_ >> 17U;
        random_ ^= random_ << 5U;
        sum += static_cast<double>(random_) / 4294967296.0 - 0.5;
    }
    return sum;
}

glm::dvec3 Wind::step(double above_ground_m, double airspeed_m_s) {
    const Turbulence air = turbulence(speed_m_s_, above_ground_m, rough_air_m_s_);
    // Gusts stand in the air, and the aircraft flies through them.
    const double way_m = std::max(airspeed_m_s, 10.0) * simulation::kStepSeconds;
    const auto next = [&](double& gust, double strength_m_s, double scale_m) {
        const double kept = std::exp(-way_m / scale_m);
        gust = kept * gust + strength_m_s * std::sqrt(1.0 - kept * kept) * random();
    };
    next(gust_.x, air.level_m_s, air.level_scale_m);
    next(gust_.y, air.up_m_s, air.up_scale_m);
    next(gust_.z, air.level_m_s, air.level_scale_m);
    const glm::dvec3 along(-std::sin(from_rad_), 0.0, std::cos(from_rad_));
    const glm::dvec3 across(-along.z, 0.0, along.x);
    return mean_m_s(above_ground_m) + gust_.x * along + gust_.z * across + glm::dvec3(0.0, gust_.y, 0.0);
}

void Wind::restart() {
    gust_ = glm::dvec3(0.0);
    random_ = kSeed;
}

std::string Wind::report() const {
    if (speed_m_s_ <= 0.0) {
        return "Wind calm";
    }
    const long degrees = (std::lround(glm::degrees(from_rad_) / 10.0) * 10 % 360 + 360) % 360;
    return std::format("Wind {:03} at {}", degrees == 0 ? 360 : degrees, std::lround(speed_m_s_ / kKnot));
}

double heading_for_course(double course_rad, const glm::dvec2& wind_m_s, double airspeed_m_s) {
    if (airspeed_m_s <= 0.0) {
        return course_rad;
    }
    const double to_the_right = wind_m_s.x * std::cos(course_rad) - wind_m_s.y * std::sin(course_rad);
    return course_rad - std::asin(std::clamp(to_the_right / airspeed_m_s, -0.5, 0.5));
}

} // namespace circuit::game
