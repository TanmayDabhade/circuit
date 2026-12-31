#include "game/solid_builder.h"

#include "engine/core/stroke_font.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <numbers>

namespace circuit::game {
namespace {

glm::u8vec4 color_of(const Paint& paint) {
    const auto byte = [](double value) {
        return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
    };
    return {byte(paint.r), byte(paint.g), byte(paint.b), byte(paint.glow)};
}

double cross(const glm::dvec2& a, const glm::dvec2& b) {
    return a.x * b.y - a.y * b.x;
}

/// Cuts off one corner after another. Returns indices into `outline`, three for each triangle.
std::vector<std::size_t> triangles_of(const std::vector<glm::dvec2>& outline) {
    std::vector<std::size_t> left(outline.size());
    for (std::size_t i = 0; i < left.size(); ++i) {
        left[i] = i;
    }
    std::vector<std::size_t> result;
    while (left.size() > 2) {
        const std::size_t before = left.size();
        for (std::size_t i = 0; i < left.size(); ++i) {
            const std::size_t ia = left[(i + left.size() - 1) % left.size()];
            const std::size_t ib = left[i];
            const std::size_t ic = left[(i + 1) % left.size()];
            const glm::dvec2 a = outline[ia];
            const glm::dvec2 b = outline[ib];
            const glm::dvec2 c = outline[ic];
            if (cross(b - a, c - b) <= 0.0) {
                continue;
            }
            const bool blocked = std::ranges::any_of(left, [&](std::size_t other) {
                const glm::dvec2 p = outline[other];
                return other != ia && other != ib && other != ic && cross(b - a, p - a) >= 0.0 &&
                       cross(c - b, p - b) >= 0.0 && cross(a - c, p - c) >= 0.0;
            });
            if (!blocked) {
                result.insert(result.end(), {ia, ib, ic});
                left.erase(left.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
        if (left.size() == before) {
            break; // Not a simple outline. What is found so far is better than none.
        }
    }
    return result;
}

} // namespace

void SolidBuilder::skin(const std::vector<std::vector<glm::dvec3>>& rings, const Paint& paint, bool closed,
                        bool capped) {
    const std::size_t count = rings.front().size();
    std::vector<std::vector<glm::dvec3>> points = rings;
    for (auto& one : points) {
        for (glm::dvec3& point : one) {
            point = placed(point);
        }
    }
    std::vector<std::vector<glm::dvec3>> normals(rings.size(), std::vector<glm::dvec3>(count));
    const std::size_t steps = closed ? count : count - 1;
    for (std::size_t i = 0; i + 1 < rings.size(); ++i) {
        for (std::size_t j = 0; j < steps; ++j) {
            const std::size_t k = (j + 1) % count;
            const glm::dvec3 normal =
                glm::cross(points[i + 1][k] - points[i][j], points[i + 1][j] - points[i][k]);
            for (glm::dvec3* const target :
                 {&normals[i][j], &normals[i][k], &normals[i + 1][j], &normals[i + 1][k]}) {
                *target += normal;
            }
        }
    }
    const auto first = static_cast<std::uint32_t>(mesh_.positions.size());
    for (std::size_t i = 0; i < rings.size(); ++i) {
        for (std::size_t j = 0; j < count; ++j) {
            const double length = glm::length(normals[i][j]);
            mesh_.positions.emplace_back(points[i][j]);
            mesh_.normals.emplace_back(length > 0.0 ? normals[i][j] / length : glm::dvec3(0.0, 1.0, 0.0));
            mesh_.uvs.emplace_back(j, i);
            mesh_.colors.push_back(color_of(paint));
        }
    }
    for (std::size_t i = 0; i + 1 < rings.size(); ++i) {
        for (std::size_t j = 0; j < steps; ++j) {
            const auto a = first + static_cast<std::uint32_t>(i * count + j);
            const auto b = first + static_cast<std::uint32_t>(i * count + (j + 1) % count);
            const auto up = static_cast<std::uint32_t>(count);
            for (const std::uint32_t index : {a, b, b + up, a, b + up, a + up}) {
                mesh_.indices.push_back(index);
            }
        }
    }
    if (!closed || !capped) {
        return;
    }
    for (const bool last : {false, true}) {
        const auto& end = last ? points.back() : points.front();
        glm::dvec3 middle(0.0);
        for (const glm::dvec3& point : end) {
            middle += point / static_cast<double>(count);
        }
        glm::dvec3 normal = glm::cross(end[count / 4] - middle, end[count / 2] - middle);
        if (glm::length(normal) < 1e-14) {
            continue; // Drawn together to a point.
        }
        normal = glm::normalize(last ? normal : -normal);
        const auto center = static_cast<std::uint32_t>(mesh_.positions.size());
        const auto add = [&](const glm::dvec3& point, const glm::vec2& uv) {
            mesh_.positions.emplace_back(point);
            mesh_.normals.emplace_back(normal);
            mesh_.uvs.push_back(uv);
            mesh_.colors.push_back(color_of(paint));
        };
        add(middle, glm::vec2(0.0F));
        for (std::size_t j = 0; j < count; ++j) {
            const double angle = 2.0 * std::numbers::pi * static_cast<double>(j) / static_cast<double>(count);
            add(end[j], glm::vec2(std::cos(angle), std::sin(angle)));
        }
        for (std::uint32_t j = 0; j < count; ++j) {
            const std::uint32_t a = center + 1 + j;
            const auto b = center + 1 + (j + 1) % static_cast<std::uint32_t>(count);
            for (const std::uint32_t index : {center, last ? a : b, last ? b : a}) {
                mesh_.indices.push_back(index);
            }
        }
    }
}

void SolidBuilder::turned(std::span<const glm::dvec2> profile, const Paint& paint, int segments) {
    for (std::size_t i = 0; i + 1 < profile.size(); ++i) {
        std::vector<std::vector<glm::dvec3>> rings;
        for (const glm::dvec2& point : {profile[i], profile[i + 1]}) {
            const double radius = std::max(point.x, 1e-6);
            rings.push_back(ring({0.0, 0.0, point.y}, {radius, 0.0, 0.0}, {0.0, radius, 0.0}, 2.0, segments));
        }
        skin(rings, paint, true, false);
    }
}

void SolidBuilder::cylinder(const glm::dvec2& center, double z0, double z1, double radius0, double radius1,
                            const Paint& paint, int segments) {
    skin({ring({center, z0}, {radius0, 0.0, 0.0}, {0.0, radius0, 0.0}, 2.0, segments),
          ring({center, z1}, {radius1, 0.0, 0.0}, {0.0, radius1, 0.0}, 2.0, segments)},
         paint);
}

void SolidBuilder::rod(const std::vector<glm::dvec3>& path, double radius, const Paint& paint, int segments) {
    std::vector<std::vector<glm::dvec3>> rings;
    glm::dvec3 side(0.0);
    for (std::size_t i = 0; i < path.size(); ++i) {
        const glm::dvec3 along =
            glm::normalize(path[std::min(i + 1, path.size() - 1)] - path[i == 0 ? 0 : i - 1]);
        if (i == 0) {
            side = glm::cross(along, std::abs(along.y) < 0.8 ? glm::dvec3(0.0, 1.0, 0.0)
                                                             : glm::dvec3(1.0, 0.0, 0.0));
        }
        side = glm::normalize(side - along * glm::dot(side, along)); // Carried along, so it never twists.
        rings.push_back(ring(path[i], side * radius, glm::cross(along, side) * radius, 2.0, segments));
    }
    skin(rings, paint);
}

void SolidBuilder::box(const glm::dvec3& low, const glm::dvec3& high, const Paint& paint) {
    plate({{low.x, low.y}, {high.x, low.y}, {high.x, high.y}, {low.x, high.y}}, low.z, high.z, paint);
    face({glm::dvec3(low.x, high.y, low.z), glm::dvec3(high.x, high.y, low.z),
          glm::dvec3(high.x, low.y, low.z), glm::dvec3(low.x, low.y, low.z)},
         paint);
}

void SolidBuilder::plate(const std::vector<glm::dvec2>& outline, double z0, double z1, const Paint& paint) {
    const auto first = static_cast<std::uint32_t>(mesh_.positions.size());
    const glm::dvec3 normal = glm::normalize(glm::dvec3(place_ * glm::dvec4(0.0, 0.0, 1.0, 0.0)));
    for (const glm::dvec2& point : outline) {
        mesh_.positions.emplace_back(placed({point, z1}));
        mesh_.normals.emplace_back(normal);
        mesh_.uvs.emplace_back(point);
        mesh_.colors.push_back(color_of(paint));
    }
    for (const std::size_t index : triangles_of(outline)) {
        mesh_.indices.push_back(first + static_cast<std::uint32_t>(index));
    }
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const glm::dvec2 a = outline[i];
        const glm::dvec2 b = outline[(i + 1) % outline.size()];
        face({glm::dvec3(a, z0), glm::dvec3(b, z0), glm::dvec3(b, z1), glm::dvec3(a, z1)}, paint);
    }
}

void SolidBuilder::face(const std::array<glm::dvec3, 4>& corners, const Paint& paint) {
    world::add_face(mesh_, {placed(corners[0]), placed(corners[1]), placed(corners[2]), placed(corners[3])},
                    paint);
}

void SolidBuilder::line(const glm::dvec2& from, const glm::dvec2& to, double z, double width,
                        const Paint& paint) {
    world::add_line(mesh_, placed({from, z}), placed({to, z}),
                    glm::normalize(glm::dvec3(place_ * glm::dvec4(0.0, 0.0, 1.0, 0.0))), width, paint);
}

void SolidBuilder::text(const glm::dvec2& center, double z, double capital, std::string_view text,
                        const Paint& paint, double turn_rad) {
    const glm::dvec2 right(std::cos(turn_rad), std::sin(turn_rad));
    const glm::dvec2 up(-right.y, right.x);
    // Tall narrow letters, as on the panels: these are 0.75 of their usual width.
    constexpr double kNarrow = 0.75;
    const double width = static_cast<double>(core::text_width(text)) * kNarrow;
    for (const core::FontStroke& stroke : core::text_strokes(text)) {
        const auto place = [&](const glm::vec2& point) {
            return center + (right * (static_cast<double>(point.x) * kNarrow - width / 2.0) +
                             up * (static_cast<double>(point.y) - 0.5)) *
                                capital;
        };
        line(place(stroke.from), place(stroke.to), z, core::kFontStrokeWidth * capital, paint);
    }
}

std::vector<glm::dvec3> ring(const glm::dvec3& center, const glm::dvec3& half_x, const glm::dvec3& half_y,
                             double squareness, int points) {
    std::vector<glm::dvec3> result;
    result.reserve(static_cast<std::size_t>(points));
    for (int i = 0; i < points; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / points;
        const auto along = [&](double value) {
            return std::copysign(std::pow(std::abs(value), 2.0 / squareness), value);
        };
        result.push_back(center + half_x * along(std::cos(angle)) + half_y * along(std::sin(angle)));
    }
    return result;
}

} // namespace circuit::game
