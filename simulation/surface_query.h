#pragma once

#include "simulation/geodesy.h"

#include <glm/vec3.hpp>

namespace circuit::simulation {

enum class SurfaceKind { kTerrain, kWater, kTaxiway, kRunway };

struct SurfaceSample {
    double height_m = 0.0;       ///< Above the ellipsoid.
    glm::dvec3 normal_ecef{0.0}; ///< Unit length, pointing out of the ground.
    SurfaceKind kind = SurfaceKind::kTerrain;
};

/// How the simulation asks the world what is under a point. The world implements it; the simulation never
/// sees tiles, meshes or files. This is a virtual interface because the two libraries must not depend on each
/// other.
///
/// Implementations must be pure for the duration of a step: the same position gives the same answer. They are
/// called several times per step and must not allocate, block or throw.
class SurfaceQuery {
public:
    SurfaceQuery() = default;
    SurfaceQuery(const SurfaceQuery&) = default;
    SurfaceQuery& operator=(const SurfaceQuery&) = default;
    virtual ~SurfaceQuery() = default;

    /// The highest ground at this latitude and longitude. The height in `position` is ignored.
    virtual SurfaceSample sample(const GeodeticPosition& position) const = 0;
};

} // namespace circuit::simulation
