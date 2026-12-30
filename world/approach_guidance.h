#pragma once

#include "simulation/geodesy.h"

#include <array>
#include <cstddef>
#include <glm/vec3.hpp>

namespace circuit::world {

/// Where an aircraft is on its way to a runway. Pilot's view: right and high are positive.
struct ApproachPosition {
    double to_threshold_m = 0.0; ///< Along the runway's direction; negative past the threshold.
    double right_m = 0.0;        ///< Of the extended centreline.
    double above_threshold_m = 0.0;
    /// From the glide path, as an angle at the aim point. Needs a place before the aim point.
    double glide_path_error_rad = 0.0;
};

/// The 3 degree glide path to one end of a runway, and the four lights beside it (PAPI). On the path a pilot
/// sees two white and two red, higher more white, lower more red.
class ApproachGuidance {
public:
    static constexpr double kGlidePathDeg = 3.0;
    static constexpr double kAimPointM = 300.0; ///< Past the threshold.
    static constexpr std::size_t kLights = 4;

    /// `threshold` is on the ground at the centreline, `heading_rad` the direction of landing.
    ApproachGuidance(const simulation::GeodeticPosition& threshold, double heading_rad,
                     double runway_width_m);

    /// How white each light looks from a place: 1 white, 0 red, between them only within the narrow
    /// transition. From the left as the pilot sees them: the lowest angle first, the runway beyond the last.
    /// The angle alone decides; the lights shine only towards the approach, which is for the drawing.
    std::array<double, kLights> whiteness(const glm::dvec3& eye_ecef_m) const;
    /// The angle above the horizon at which light `index` changes.
    static double setting_rad(std::size_t index);
    const std::array<glm::dvec3, kLights>& lights_ecef_m() const { return lights_ecef_m_; }

    ApproachPosition position(const glm::dvec3& aircraft_ecef_m) const;

private:
    simulation::LocalFrame aim_; ///< At the aim point.
    glm::dvec3 forward_;         ///< Direction of landing in that frame.
    glm::dvec3 right_;
    std::array<glm::dvec3, kLights> lights_ecef_m_;
};

} // namespace circuit::world
