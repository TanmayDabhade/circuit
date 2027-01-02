#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_configuration.h"

#include <filesystem>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::aircraft {

/// How a control surface of the 3D model turns. All vectors are in the model file's own axes.
struct ControlSurface {
    std::string node; ///< Name of the joint in the model.
    glm::dvec3 hinge_a{0.0};
    glm::dvec3 hinge_b{0.0};      ///< Positive angles turn right-handed about the direction from a to b.
    double elevator_rad = 0.0;    ///< Angle at full back stick.
    double aileron_rad = 0.0;     ///< Angle at full right stick.
    double rudder_rad = 0.0;      ///< Angle at full right pedal.
    double trailing_flap = 0.0;   ///< Angle for each radian of trailing-edge flap.
    double leading_flap = 0.0;    ///< Angle for each radian of leading-edge flap.
    double speed_brake_rad = 0.0; ///< Angle with the speed brake open.
    double hook_rad = 0.0;        ///< Angle with the arresting hook down.
};

/// A leg, wheel or door of the landing gear. The model file shows the gear down.
struct GearPart {
    std::string node;
    glm::dvec3 pivot{0.0};                 ///< The joint, in the model file's axes, with the gear down.
    glm::dquat stowed{1.0, 0.0, 0.0, 0.0}; ///< Turn from gear down to gear up, before the turn of its parent.
    double moves_from = 0.0;               ///< Gear extension at which it begins to leave the stowed place.
    double moves_to = 1.0;                 ///< Gear extension at which it is down.
    std::optional<glm::dvec3>
        steer_axis; ///< Up along the axis about which the nose wheel steers, if it does.
};

/// A door of a weapon bay, or the canopy. The model file shows it shut.
struct BayPart {
    std::string node;
    glm::dvec3 pivot{0.0};
    glm::dquat open{1.0, 0.0, 0.0, 0.0}; ///< Turn from shut to open.
};

/// Where the exhaust comes out, in body axes. With x above 0 there are two, the other on the left.
struct Nozzle {
    glm::dvec3 exit_m{0.0};
    double half_width_m = 0.0;
    double half_height_m = 0.0;
    /// The control surface of the model that the jet follows, on the right side if there are two: thrust
    /// vectoring. Without one the nozzle is fixed.
    std::optional<ControlSurface> steered_by;
};

/// The right wing seen from above, in body axes; the left one mirrors it. For the mist that forms over it.
struct WingOutline {
    glm::dvec3 root_front_m{0.0};
    glm::dvec3 root_back_m{0.0};
    glm::dvec3 tip_front_m{0.0};
    glm::dvec3 tip_back_m{0.0};
    std::optional<glm::dvec3> strake_m; ///< Where the vortex of the strake ahead of the wing begins.
};

struct ModelDefinition {
    std::string file; ///< Relative to the definition file.
    /// Compass direction of the nose in the model file, turned to -Z when placed: 0 for -Z, 90 for +X.
    double nose_azimuth_deg = 0.0;
    /// The point of the model that coincides with the aircraft origin.
    glm::dvec3 origin_m{0.0};
    std::vector<ControlSurface> surfaces;
    std::vector<GearPart> gear;
    std::vector<BayPart> bays;     ///< Of aircraft that carry weapons inside.
    std::optional<BayPart> canopy; ///< If it opens.
    std::optional<Nozzle> nozzle;
    std::optional<WingOutline> wing;
};

/// One aircraft type: what the simulation needs and what the renderer needs, from one data file.
struct AircraftDefinition {
    simulation::AircraftConfiguration configuration;
    ModelDefinition model;
};

/// Reads a complete aircraft or a physics-only profile. No model is synthesized.
core::Result<simulation::AircraftConfiguration>
load_aircraft_configuration(const std::filesystem::path& path);

/// Loads and validates `aircraft.cfg`. Missing, malformed, out-of-range and unknown keys are errors.
core::Result<AircraftDefinition> load_aircraft_definition(const std::filesystem::path& path);
core::Result<AircraftDefinition> parse_aircraft_definition(std::string_view text, const std::string& name);

} // namespace circuit::aircraft
