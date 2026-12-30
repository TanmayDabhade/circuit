#include "world/approach_guidance.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::world {
namespace {

// The usual settings for a 3 degree path: 2 deg 30', 2 deg 50', 3 deg 10' and 3 deg 30', the highest next to
// the runway; FAA manuals of type L-880 lights give the same as 30' and 10' above and below the path.
constexpr std::array<double, ApproachGuidance::kLights> kSettingsDeg = {2.0 + 30.0 / 60.0, 2.0 + 50.0 / 60.0,
                                                                        3.0 + 10.0 / 60.0, 3.0 + 30.0 / 60.0};
/// ICAO Annex 14, 5.3.5.30: from red to white within 3 minutes of arc.
constexpr double kTransitionDeg = 3.0 / 60.0;
constexpr double kFromRunwayEdgeM = 15.0; ///< The nearest light.
constexpr double kSpacingM = 9.0;

simulation::GeodeticPosition moved(const simulation::GeodeticPosition& place, double heading_rad,
                                   double distance_m) {
    const glm::dvec3 there = simulation::LocalFrame(place).position_to_ecef(
        {std::sin(heading_rad) * distance_m, 0.0, -std::cos(heading_rad) * distance_m});
    simulation::GeodeticPosition result = simulation::geodetic_from_ecef(there);
    result.height_m = place.height_m; // Airfields are level: they follow the ellipsoid.
    return result;
}

} // namespace

ApproachGuidance::ApproachGuidance(const simulation::GeodeticPosition& threshold, double heading_rad,
                                   double runway_width_m)
    : aim_(moved(threshold, heading_rad, kAimPointM)),
      forward_(std::sin(heading_rad), 0.0, -std::cos(heading_rad)),
      right_(std::cos(heading_rad), 0.0, std::sin(heading_rad)), lights_ecef_m_{} {
    for (std::size_t i = 0; i < kLights; ++i) {
        const double left_m =
            runway_width_m / 2.0 + kFromRunwayEdgeM + kSpacingM * static_cast<double>(kLights - 1 - i);
        lights_ecef_m_[i] = aim_.position_to_ecef(-left_m * right_);
    }
}

double ApproachGuidance::setting_rad(std::size_t index) {
    return glm::radians(kSettingsDeg.at(index));
}

std::array<double, ApproachGuidance::kLights>
ApproachGuidance::whiteness(const glm::dvec3& eye_ecef_m) const {
    std::array<double, kLights> result{};
    for (std::size_t i = 0; i < kLights; ++i) {
        const glm::dvec3 offset_m = aim_.vector_to_local(eye_ecef_m - lights_ecef_m_[i]);
        const double angle_deg = glm::degrees(std::atan2(offset_m.y, std::hypot(offset_m.x, offset_m.z)));
        result[i] = std::clamp((angle_deg - kSettingsDeg[i]) / kTransitionDeg + 0.5, 0.0, 1.0);
    }
    return result;
}

ApproachPosition ApproachGuidance::position(const glm::dvec3& aircraft_ecef_m) const {
    const glm::dvec3 local_m = aim_.position_to_local(aircraft_ecef_m);
    const double to_aim_m = -glm::dot(local_m, forward_);
    ApproachPosition result;
    result.to_threshold_m = to_aim_m - kAimPointM;
    result.right_m = glm::dot(local_m, right_);
    result.above_threshold_m = local_m.y;
    result.glide_path_error_rad = std::atan2(local_m.y, to_aim_m) - glm::radians(kGlidePathDeg);
    return result;
}

} // namespace circuit::world
