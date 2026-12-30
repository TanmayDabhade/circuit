#include "simulation/surface_sweep.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <numeric>

namespace circuit::simulation {

std::optional<SurfaceHit> sweep_surface(const SurfaceQuery& surface, const glm::dvec3& start_m,
                                        const glm::dvec3& end_m, double clearance_m) {
    const auto delta_m = end_m - start_m;
    const auto probe = [&](double t) {
        const auto point = geodetic_from_ecef(start_m + delta_m * t);
        return SurfaceHit{t, point, surface.sample(point)};
    };
    const auto gap = [clearance_m](const SurfaceHit& hit) {
        return hit.position.height_m - hit.surface.height_m - clearance_m;
    };
    // N08: at 360 m/s a two metre step can lie entirely between tick endpoints.
    // Cap work even for velocities far above the supported aircraft envelope.
    const double length_m = glm::length(delta_m);
    const int intervals = static_cast<int>(std::clamp(std::ceil(length_m / 0.75), 1.0, 128.0));
    auto hit = probe(0);
    if (gap(hit) < -1e-6 || (gap(hit) <= 0 && glm::dot(delta_m, hit.surface.normal_ecef) <= 0)) {
        return hit;
    }
    double clear = 0;
    for (int i = 1; i <= intervals; ++i) {
        hit = probe(static_cast<double>(i) / intervals);
        if (gap(hit) > 0) {
            clear = hit.fraction;
            continue;
        }
        // Keep the surface on the high side of a discontinuous runway lip.
        for (int j = 0; j < 24 && (hit.fraction - clear) * length_m > 1e-5; ++j) {
            const auto mid = probe(std::midpoint(clear, hit.fraction));
            if (gap(mid) > 0)
                clear = mid.fraction;
            else
                hit = mid;
        }
        return hit;
    }
    return std::nullopt;
}

} // namespace circuit::simulation
