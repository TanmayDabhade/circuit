#pragma once

#include "simulation/geodesy.h"

#include <glm/vec3.hpp>
#include <optional>

namespace circuit::simulation {

enum class SurfaceKind { kTerrain, kWater, kTaxiway, kRunway };

struct SurfaceSample {
    double height_m = 0.0;       ///< Above the ellipsoid.
    glm::dvec3 normal_ecef{0.0}; ///< Unit length, pointing out of the ground.
    SurfaceKind kind = SurfaceKind::kTerrain;
};

/// A cable across a runway that stops an aircraft by its hook. Both ends are on the ground.
struct ArrestingCable {
    glm::dvec3 from_ecef_m{0.0};
    glm::dvec3 to_ecef_m{0.0};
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

    /// The arresting cable within reach of an aircraft there, if any. Asked while a hook drags over the
    /// ground.
    virtual std::optional<ArrestingCable> arresting_cable(const GeodeticPosition& /*position*/) const {
        return std::nullopt;
    }
};

} // namespace circuit::simulation
