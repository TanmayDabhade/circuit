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

world::Paint plain(const Paint& paint) {
    return {paint.r, paint.g, paint.b, paint.glow};
}

/// A point between b and c on a smooth curve through all four (Catmull and Rom).
template <typename T> T between(const T& a, const T& b, const T& c, const T& d, double t) {
    return 0.5 * (2.0 * b + (c - a) * t + (2.0 * a - 5.0 * b + 4.0 * c - d) * (t * t) +
                  (3.0 * b - 3.0 * c + d - a) * (t * t * t));
}

} // namespace

void SolidBuilder::finish_from(std::size_t first_vertex, const Paint& paint) {
    const auto code = static_cast<float>(static_cast<int>(paint.finish) + (casts_shadow_ ? 0 : kNoShadow));
    for (std::size_t i = first_vertex; i < mesh_.uvs.size(); ++i) {
        mesh_.uvs[i] = {code, 1.0F};
    }
}

void SolidBuilder::loft(const std::vector<Section>& sections, const Paint& paint, int steps, int points) {
    std::vector<std::vector<glm::dvec3>> rings;
    for (std::size_t i = 0; i + 1 < sections.size(); ++i) {
        const Section& a = sections[i == 0 ? 0 : i - 1];
        const Section& b = sections[i];
        const Section& c = sections[i + 1];
        const Section& d = sections[std::min(i + 2, sections.size() - 1)];
        for (int step = 0; step < steps + (i + 2 == sections.size() ? 1 : 0); ++step) {
            const double t = static_cast<double>(step) / steps;
            const glm::dvec3 half_x = between(a.half_x, b.half_x, c.half_x, d.half_x, t);
            glm::dvec3 half_y = between(a.half_y, b.half_y, c.half_y, d.half_y, t);
            if (glm::dot(glm::cross(half_x, half_y), sections.back().center - sections.front().center) <
                0.0) {
                half_y = -half_y; // So that the skin faces out, whichever way the axes were given.
            }
            rings.push_back(ring(between(a.center, b.center, c.center, d.center, t), half_x, half_y,
                                 std::lerp(b.squareness, c.squareness, t), points));
        }
    }
    skin(rings, paint);
}

void SolidBuilder::skin(const std::vector<std::vector<glm::dvec3>>& rings, const Paint& paint, bool closed,
                        bool capped) {
    const std::size_t count = rings.front().size();
    const std::size_t first_vertex = mesh_.positions.size();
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
    finish_from(first_vertex, paint);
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
    finish_from(first_vertex, paint);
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
    const glm::dvec3 middle = (low + high) / 2.0;
    const glm::dvec3 half = (high - low) / 2.0;
    const double thinnest = std::min({half.x, half.y, half.z});
    const double round =
        thinnest < 0.0004 || paint.finish == Finish::kFlat ? 0.0 : std::min(thinnest * 0.3, 0.0025);
    const glm::dmat3 turn(place_);
    const std::size_t first = mesh_.positions.size();
    // Three points at each corner, one on each of its faces. Between faces the light turns smoothly.
    const auto index_of = [&](int corner, int axis) {
        return static_cast<std::uint32_t>(first) + static_cast<std::uint32_t>(corner * 3 + axis);
    };
    for (int corner = 0; corner < 8; ++corner) {
        const glm::dvec3 sign((corner & 1) != 0 ? 1.0 : -1.0, (corner & 2) != 0 ? 1.0 : -1.0,
                              (corner & 4) != 0 ? 1.0 : -1.0);
        for (int axis = 0; axis < 3; ++axis) {
            glm::dvec3 point = half - glm::dvec3(round);
            point[axis] = half[axis];
            glm::dvec3 normal(0.0);
            normal[axis] = sign[axis];
            mesh_.positions.emplace_back(placed(middle + point * sign));
            mesh_.normals.emplace_back(glm::normalize(turn * normal));
            mesh_.uvs.emplace_back(0.0F);
            mesh_.colors.push_back(color_of(paint));
        }
    }
    const auto add = [&](std::array<std::uint32_t, 3> corners) {
        // Wound so that its front is where its normals point.
        const auto at = [&](int i) {
            return glm::dvec3(mesh_.positions[corners.at(static_cast<std::size_t>(i))]);
        };
        glm::dvec3 out(0.0);
        for (const std::uint32_t corner : corners) {
            out += glm::dvec3(mesh_.normals[corner]);
        }
        if (glm::dot(glm::cross(at(1) - at(0), at(2) - at(0)), out) < 0.0) {
            std::swap(corners[1], corners[2]);
        }
        mesh_.indices.insert(mesh_.indices.end(), corners.begin(), corners.end());
    };
    for (int axis = 0; axis < 3; ++axis) {
        const int u = 1 << ((axis + 1) % 3);
        const int v = 1 << ((axis + 2) % 3);
        for (const int side : {0, 1 << axis}) {
            add({index_of(side, axis), index_of(side | u, axis), index_of(side | u | v, axis)});
            add({index_of(side, axis), index_of(side | u | v, axis), index_of(side | v, axis)});
        }
        if (round == 0.0) {
            continue;
        }
        // The four edges along this axis, between the faces of the other two.
        const int other = (axis + 1) % 3;
        const int third = (axis + 2) % 3;
        for (const int from : {0, u, v, u | v}) {
            const int to = from | (1 << axis);
            add({index_of(from, other), index_of(to, other), index_of(to, third)});
            add({index_of(from, other), index_of(to, third), index_of(from, third)});
        }
    }
    if (round > 0.0) {
        for (int corner = 0; corner < 8; ++corner) {
            add({index_of(corner, 0), index_of(corner, 1), index_of(corner, 2)});
        }
    }
    finish_from(first, paint);
}

void SolidBuilder::plate(const std::vector<glm::dvec2>& outline, double z0, double z1, const Paint& paint) {
    const auto first = static_cast<std::uint32_t>(mesh_.positions.size());
    const glm::dvec3 normal = glm::normalize(glm::dvec3(place_ * glm::dvec4(0.0, 0.0, 1.0, 0.0)));
    const auto count = static_cast<std::uint32_t>(outline.size());
    const bool rounded = z1 - z0 > 0.001 && paint.finish != Finish::kFlat;
    const double round = rounded ? std::min((z1 - z0) * 0.2, 0.0015) : 0.0;
    std::vector<glm::dvec2> top;
    top.reserve(outline.size());
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const glm::dvec2 point = outline[i];
        const glm::dvec2 before = glm::normalize(point - outline[(i + outline.size() - 1) % outline.size()]);
        const glm::dvec2 after = glm::normalize(outline[(i + 1) % outline.size()] - point);
        const glm::dvec2 inward = glm::dvec2(-before.y, before.x) + glm::dvec2(-after.y, after.x);
        top.push_back(point + inward * (round / std::max(1.0 + glm::dot(before, after), 0.3)));
    }
    for (const glm::dvec2& point : top) {
        mesh_.positions.emplace_back(placed({point, z1}));
        mesh_.normals.emplace_back(normal);
        mesh_.uvs.emplace_back(0.0F);
        mesh_.colors.push_back(color_of(paint));
    }
    for (const std::size_t index : triangles_of(top)) {
        mesh_.indices.push_back(first + static_cast<std::uint32_t>(index));
    }
    finish_from(first, paint);
    for (std::uint32_t i = 0; i < count; ++i) {
        const glm::dvec2 a = outline[i];
        const glm::dvec2 b = outline[(i + 1) % count];
        const auto side = static_cast<std::uint32_t>(mesh_.positions.size());
        face({glm::dvec3(a, z0), glm::dvec3(b, z0), glm::dvec3(b, z1 - round), glm::dvec3(a, z1 - round)},
             paint);
        if (rounded) { // Corners 2 and 3 of the side are its upper edge.
            for (const std::uint32_t index : {side + 3, side + 2, first + (i + 1) % count, side + 3,
                                              first + (i + 1) % count, first + i}) {
                mesh_.indices.push_back(index);
            }
        }
    }
}

void SolidBuilder::face(const std::array<glm::dvec3, 4>& corners, const Paint& paint) {
    const std::size_t first = mesh_.positions.size();
    world::add_face(mesh_, {placed(corners[0]), placed(corners[1]), placed(corners[2]), placed(corners[3])},
                    plain(paint));
    finish_from(first, paint);
}

void SolidBuilder::line(const glm::dvec2& from, const glm::dvec2& to, double z, double width,
                        const Paint& paint) {
    const std::size_t first = mesh_.positions.size();
    world::add_line(mesh_, placed({from, z}), placed({to, z}),
                    glm::normalize(glm::dvec3(place_ * glm::dvec4(0.0, 0.0, 1.0, 0.0))), width, plain(paint));
    finish_from(first, paint);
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
