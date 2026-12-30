#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_configuration.h"

#include <filesystem>
#include <glm/vec3.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::aircraft {

/// How a control surface of the 3D model turns. All vectors are in the model file's own axes.
struct ControlSurface {
    std::string node; ///< Name of the joint in the model.
    glm::dvec3 hinge_a{0.0};
    glm::dvec3 hinge_b{0.0};   ///< Positive angles turn right-handed about the direction from a to b.
    double elevator_rad = 0.0; ///< Angle at full back stick.
    double aileron_rad = 0.0;  ///< Angle at full right stick.
    double rudder_rad = 0.0;   ///< Angle at full right pedal.
};

struct ModelDefinition {
    std::string file; ///< Relative to the definition file.
    /// Compass direction of the nose in the model file, turned to -Z when placed: 0 for -Z, 90 for +X.
    double nose_azimuth_deg = 0.0;
    /// The point of the model that coincides with the aircraft origin.
    glm::dvec3 origin_m{0.0};
    std::vector<ControlSurface> surfaces;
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
