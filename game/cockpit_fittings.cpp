#include "game/cockpit_fittings.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::game {

TubStation station_at(std::span<const TubStation> stations, double z_m) {
    std::size_t i = 0;
    while (i + 2 < stations.size() && stations[i + 1].z_m < z_m) {
        ++i;
    }
    const TubStation& a = stations[i];
    const TubStation& b = stations[i + 1];
    const double t = std::clamp((z_m - a.z_m) / (b.z_m - a.z_m), 0.0, 1.0);
    return {z_m, glm::mix(a.sill_half_m, b.sill_half_m, t), glm::mix(a.sill_height_m, b.sill_height_m, t),
            glm::mix(a.wall_half_m, b.wall_half_m, t)};
}

glm::dmat4 turned_to(const glm::dvec3& origin, double lean_deg, double turn_deg) {
    const glm::dmat4 turned = glm::rotate(glm::translate(glm::dmat4(1.0), origin), glm::radians(turn_deg),
                                          glm::dvec3(0.0, 1.0, 0.0));
    return glm::rotate(turned, glm::radians(-lean_deg), glm::dvec3(1.0, 0.0, 0.0));
}

glm::dvec2 mm(double x, double y) {
    return glm::dvec2(x, y) * 0.001;
}

glm::dmat4 lying(const glm::dvec3& place, const glm::dvec3& out, const glm::dvec3& right) {
    const glm::dvec3 z = glm::normalize(out);
    const glm::dvec3 y = glm::normalize(glm::cross(z, right));
    return {glm::dvec4(glm::cross(y, z), 0.0), glm::dvec4(y, 0.0), glm::dvec4(z, 0.0),
            glm::dvec4(place, 1.0)};
}

void add_screw_head(SolidBuilder& solid, const glm::dvec2& at, double z, double radius, const Paint& paint) {
    solid.cylinder(at, z, z + radius * 0.35, radius, radius * 0.86, paint, 12);
    solid.line(at - glm::dvec2(radius * 0.5, 0.0), at + glm::dvec2(radius * 0.5, 0.0),
               z + radius * 0.35 + 0.0001, radius * 0.22, kBlack);
    solid.line(at - glm::dvec2(0.0, radius * 0.5), at + glm::dvec2(0.0, radius * 0.5),
               z + radius * 0.35 + 0.0001, radius * 0.22, kBlack);
}

void add_cover(SolidBuilder& solid, const glm::dvec2& middle, const glm::dvec2& half, double z,
               const Paint& paint, int across, int along) {
    solid.box({middle - half, z}, {middle + half, z + 0.0016}, paint);
    for (int i = 0; i < across; ++i) {
        for (int j = 0; j < along; ++j) {
            if (i > 0 && i + 1 < across && j > 0 && j + 1 < along) {
                continue;
            }
            const glm::dvec2 share(across > 1 ? 2.0 * i / (across - 1) - 1.0 : 0.0,
                                   along > 1 ? 2.0 * j / (along - 1) - 1.0 : 0.0);
            add_screw_head(solid, middle + share * (half - 0.0075), z + 0.0016, 0.0034, kMetal);
        }
    }
}

void add_folded_armrest(SolidBuilder& solid, const glm::dvec2& front, const Paint& metal,
                        const Paint& cushion) {
    const auto at = [&](double x, double y, double z) { return glm::dvec3(front.x + x, front.y + y, z); };
    const auto bar = [&](const glm::dvec3& from, const glm::dvec3& to) {
        solid.rod({from, to}, 0.0055, metal, 10);
    };
    bar(at(-0.055, 0.010, 0.006), at(0.055, 0.010, 0.006));
    bar(at(-0.055, 0.010, 0.006), at(-0.020, -0.030, 0.062));
    bar(at(0.055, 0.010, 0.006), at(0.020, -0.030, 0.062));
    solid.loft({{at(0.000, 0.000, 0.060), {0.018, 0.0, 0.0}, {0.0, 0.0, 0.006}, 5.0},
                {at(0.000, -0.015, 0.066), {0.030, 0.0, 0.0}, {0.0, 0.0, 0.010}, 4.0},
                {at(0.000, -0.135, 0.070), {0.034, 0.0, 0.0}, {0.0, 0.0, 0.011}, 4.0},
                {at(0.000, -0.155, 0.066), {0.022, 0.0, 0.0}, {0.0, 0.0, 0.006}, 4.0}},
               cushion, 3, 28);
    bar(at(-0.020, -0.115, 0.060), at(-0.020, -0.095, 0.004));
    bar(at(0.020, -0.115, 0.060), at(0.020, -0.095, 0.004));
}

} // namespace circuit::game
