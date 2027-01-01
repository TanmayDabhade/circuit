#include "game/cockpit_fittings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <utility>
#include <vector>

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

void add_dial(SolidBuilder& solid, const glm::dvec2& middle, double radius, std::string_view caption,
              std::initializer_list<std::string_view> numbers, double from_deg, double to_deg,
              double needle_deg) {
    const glm::dmat4 before = solid.frame();
    solid.set_frame(before * glm::translate(glm::dmat4(1.0), glm::dvec3(middle, 0.0)));
    const double r = radius;
    solid.box({-r - 0.0015, -r - 0.0015, 0.0}, {r + 0.0015, r + 0.0015, 0.0040}, kPlateBlack);
    for (const double x : {-1.0, 1.0}) {
        for (const double y : {-1.0, 1.0}) {
            add_screw_head(solid, glm::dvec2(x, y) * (r - 0.0018), 0.0040, 0.0026, kMetal);
        }
    }
    solid.turned(std::array<glm::dvec2, 5>{{{r, 0.0040},
                                            {r - 0.0004, 0.0082},
                                            {r - 0.0018, 0.0090},
                                            {r - 0.0030, 0.0080},
                                            {r - 0.0034, 0.0042}}},
                 kDarkGray, 40);
    solid.cylinder({0.0, 0.0}, 0.0040, 0.0044, r - 0.0030, r - 0.0030, kBlack, 36);
    const auto towards = [](double angle_deg) {
        return glm::dvec2(std::sin(glm::radians(angle_deg)), std::cos(glm::radians(angle_deg)));
    };
    const double rim = r - 0.0038;
    const auto marks = static_cast<int>(numbers.size()) - 1;
    constexpr int kBetween = 4;
    for (int i = 0; i <= marks * kBetween; ++i) {
        const glm::dvec2 out =
            towards(std::lerp(from_deg, to_deg, static_cast<double>(i) / (marks * kBetween)));
        const bool long_one = i % kBetween == 0;
        solid.line(out * (rim - (long_one ? 0.0034 : 0.0020)), out * rim, 0.0046, long_one ? 0.0007 : 0.0004,
                   kLettering);
    }
    int number = 0;
    for (const std::string_view word : numbers) {
        const glm::dvec2 out = towards(std::lerp(from_deg, to_deg, static_cast<double>(number) / marks));
        solid.text(out * (rim - 0.0034 - r * 0.13), 0.0046, r * 0.145, word, kLettering);
        ++number;
    }
    const std::size_t bar = caption.find('|');
    solid.text({0.0, r * 0.26}, 0.0046, r * 0.13, caption.substr(0, bar), kLettering);
    if (bar != std::string_view::npos) {
        solid.text({0.0, -r * 0.30}, 0.0046, r * 0.13, caption.substr(bar + 1), kLettering);
    }
    const glm::dvec2 needle = towards(needle_deg);
    solid.line(needle * -r * 0.16, needle * r * 0.50, 0.0054, r * 0.060, kLettering);
    solid.cylinder({0.0, 0.0}, 0.0046, 0.0062, r * 0.10, r * 0.09, kDarkGray, 16);
    solid.set_frame(before);
}

void add_instrument_case(SolidBuilder& solid, const RoundInstrument& instrument) {
    const glm::dvec2 at = instrument.middle_mm * 0.001;
    const double r = instrument.radius_mm * 0.001;
    solid.box({at - r - 0.0015, 0.0}, {at + r + 0.0015, 0.0022}, kPlateBlack);
    const glm::dmat4 before = solid.frame();
    solid.set_frame(before * glm::translate(glm::dmat4(1.0), glm::dvec3(at, 0.0022)));
    solid.turned(std::array<glm::dvec2, 5>{{{r + 0.0008, 0.0},
                                            {r + 0.0004, 0.0042},
                                            {r - 0.0012, 0.0050},
                                            {r - 0.0026, 0.0040},
                                            {r - 0.0030, 0.0}}},
                 kDarkGray, 40);
    solid.set_frame(before);
    for (const double x : {-1.0, 1.0}) {
        for (const double y : {-1.0, 1.0}) {
            add_screw_head(solid, at + glm::dvec2(x, y) * (r - 0.0022), 0.0022, 0.0024, kMetal);
        }
    }
}

void add_smooth_hood(SolidBuilder& solid, const glm::dmat4& panel, std::span<const glm::dvec2> outline,
                     const glm::dvec2& middle, const Paint& paint, std::span<const HoodArch> arches) {
    constexpr int kPoints = 41;
    std::vector<double> along(outline.size(), 0.0);
    for (std::size_t i = 1; i < outline.size(); ++i) {
        along.at(i) = along.at(i - 1) + glm::distance(outline[i], outline[i - 1]);
    }
    const double low = outline.front().y;
    std::vector<glm::dvec3> lip;
    std::vector<glm::dvec3> under;
    std::vector<glm::dvec3> back;
    for (int i = 0; i < kPoints; ++i) {
        const double at = along.back() * i / (kPoints - 1);
        std::size_t k = 0;
        while (k + 2 < along.size() && along.at(k + 1) < at) {
            ++k;
        }
        const glm::dvec2 point =
            glm::mix(outline[k], outline[k + 1], (at - along.at(k)) / (along.at(k + 1) - along.at(k)));
        // It stands out farthest over the top and runs out down the sides.
        const double share = std::clamp((point.y - low) / -low, 0.0, 1.0);
        const double out = 0.010 + 0.045 * std::sqrt(share);
        const glm::dvec2 inside = point + glm::normalize(middle - point) * 0.0055;
        lip.emplace_back(panel * glm::dvec4(point, out, 1.0));
        under.emplace_back(panel * glm::dvec4(inside, out - 0.0015, 1.0));
        back.emplace_back(panel * glm::dvec4(inside, -0.02, 1.0));
    }
    std::vector<std::vector<glm::dvec3>> rings{lip};
    for (const HoodArch& arch : arches) {
        std::vector<glm::dvec3> points;
        points.reserve(kPoints);
        for (int i = 0; i < kPoints; ++i) {
            const double angle = std::numbers::pi * i / (kPoints - 1);
            const double c = std::cos(angle);
            const double power = 2.0 / arch.squareness;
            points.emplace_back(
                -arch.half_m * std::copysign(std::pow(std::abs(c), power), c),
                arch.edge_m + (arch.middle_m - arch.edge_m) * std::pow(std::sin(angle), power), arch.z_m);
        }
        rings.push_back(std::move(points));
    }
    const glm::dmat4 before = solid.frame();
    solid.set_frame(glm::dmat4(1.0));
    std::ranges::reverse(rings);
    solid.skin(rings, paint, false);
    solid.skin({lip, under}, paint, false);
    solid.skin({under, back}, kBlack, false);
    solid.set_frame(before);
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
