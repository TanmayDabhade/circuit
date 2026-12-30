#pragma once

#include "simulation/surface_query.h"

#include <optional>

namespace circuit::simulation {

struct SurfaceHit {
    double fraction;
    GeodeticPosition position;
    SurfaceSample surface;
};

/// Earliest sampled crossing along a straight ECEF tick, refined on the penetrating side.
/// A point height query cannot guarantee detection of features narrower than the sample spacing.
std::optional<SurfaceHit> sweep_surface(const SurfaceQuery& surface, const glm::dvec3& start_m,
                                        const glm::dvec3& end_m, double clearance_m);

} // namespace circuit::simulation
