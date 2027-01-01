#pragma once

#include "engine/core/mesh_data.h"
#include "world/airport_layout.h"

#include <glm/vec3.hpp>
#include <vector>

namespace circuit::world {

/// Runways up to this length have no lights along the centreline.
inline constexpr double kCentrelineLightsFromM = 2000.0;

struct AirportLight {
    enum class Color { kWhite, kYellow, kRed, kGreen, kBlue };
    enum class Beam {
        kAllRound,
        kOneWay, ///< Strongest along `axis`, nothing from behind.
        /// One light of the PAPI, white above and red below its angle. `axis` is upright on the plane between
        /// the two and leans away from the approaching pilot.
        kApproachSlope,
        /// One cell of a ship's landing light: seen only within half a cell of the plane that `axis` is
        /// upright on, which leans like that of kApproachSlope.
        kCell,
    };
    Color color = Color::kWhite;
    Beam beam = Beam::kAllRound;
    /// In the axes of world::FieldFrame: x right of the runway's heading, y up, -z along it.
    glm::dvec3 position_m{0.0};
    glm::dvec3 axis{0.0, 1.0, 0.0}; ///< Unit length.
    double intensity_cd = 0.0;
};

/// Approach lights, runway edges, thresholds and ends, the centreline of runways over 2 km, taxiway and apron
/// edges, and a PAPI at both ends. Rules and their sources: docs/reference/AIRPORT_LIGHTS.md.
std::vector<AirportLight> airport_lights(const Airfield& airfield);

/// Adds a light to a mesh for shaders/light.mat. `position_m` and `axis` are in the axes of the mesh.
void add_light(core::MeshData& mesh, const AirportLight& light, const glm::dvec3& position_m,
               const glm::dvec3& axis);

/// Four vertices for each light, for shaders/light.mat, which turns them to the camera: normals are the
/// axes, colours are linear, and UVs carry the intensity in u and the beam (1 to 4) in v, with the signs of
/// the corner.
PlacedMesh light_mesh(const Airfield& airfield, const std::vector<AirportLight>& lights);

} // namespace circuit::world
