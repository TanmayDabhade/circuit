#include "game/cockpit_light.h"

#include "game/solid_builder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <map>
#include <utility>

namespace circuit::game {
namespace {

constexpr float kCellM = 0.0125F;
constexpr float kReachM = 0.75F; ///< Further than this nothing in a cockpit is in the way.
constexpr std::size_t kDirections = 24;

/// Spread evenly over a sphere (Fibonacci).
const std::array<glm::vec3, kDirections * 2>& directions() {
    static const auto all = [] {
        std::array<glm::vec3, kDirections * 2> made{};
        for (std::size_t i = 0; i < made.size(); ++i) {
            const double y = 1.0 - (2.0 * static_cast<double>(i) + 1.0) / static_cast<double>(made.size());
            const double angle = static_cast<double>(i) * 2.399963229728653; // The golden angle.
            const double out = std::sqrt(1.0 - y * y);
            made.at(i) = glm::vec3(out * std::cos(angle), y, out * std::sin(angle));
        }
        return made;
    }();
    return all;
}

bool is_lettering(const core::MeshData& mesh, std::size_t vertex) {
    return std::lround(mesh.uvs[vertex].x) % kNoShadow == static_cast<long>(Finish::kFlat);
}

bool casts_shadow(const core::MeshData& mesh, std::size_t vertex) {
    return !is_lettering(mesh, vertex) && std::lround(mesh.uvs[vertex].x) < kNoShadow;
}

} // namespace

SkyLight::SkyLight(std::span<const core::MeshData* const> meshes) {
    glm::vec3 low(std::numeric_limits<float>::max());
    glm::vec3 high(std::numeric_limits<float>::lowest());
    for (const core::MeshData* mesh : meshes) {
        for (const glm::vec3& point : mesh->positions) {
            low = glm::min(low, point);
            high = glm::max(high, point);
        }
    }
    low_m_ = low - kCellM;
    size_ = glm::ivec3(glm::ceil((high - low) / kCellM)) + 3;
    cells_.assign(static_cast<std::size_t>(size_.x) * static_cast<std::size_t>(size_.y) *
                      static_cast<std::size_t>(size_.z),
                  0);
    for (const core::MeshData* mesh : meshes) {
        for (std::size_t i = 0; i + 2 < mesh->indices.size(); i += 3) {
            if (is_lettering(*mesh, mesh->indices[i])) {
                continue;
            }
            const glm::vec3 a = mesh->positions[mesh->indices[i]];
            const glm::vec3 b = mesh->positions[mesh->indices[i + 1]] - a;
            const glm::vec3 c = mesh->positions[mesh->indices[i + 2]] - a;
            const float longest = std::max({glm::length(b), glm::length(c), glm::length(c - b)});
            const int steps = static_cast<int>(std::ceil(longest / (kCellM * 0.7F)));
            for (int u = 0; u <= steps; ++u) {
                for (int v = 0; u + v <= steps; ++v) {
                    const glm::vec3 point = a + (b * static_cast<float>(u) + c * static_cast<float>(v)) /
                                                    static_cast<float>(std::max(steps, 1));
                    const glm::ivec3 cell((point - low_m_) / kCellM);
                    cells_[index_of(cell)] = 1;
                }
            }
        }
    }
}

std::size_t SkyLight::index_of(const glm::ivec3& cell) const {
    const glm::tvec3<std::size_t> at(cell);
    const glm::tvec3<std::size_t> size(size_);
    return (at.z * size.y + at.y) * size.x + at.x;
}

bool SkyLight::solid(const glm::vec3& place) const {
    const glm::ivec3 cell(glm::floor((place - low_m_) / kCellM));
    if (glm::any(glm::lessThan(cell, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(cell, size_))) {
        return false;
    }
    return cells_[index_of(cell)] != 0;
}

double SkyLight::at(const glm::vec3& place, const glm::vec3& normal) const {
    // Starts clear of the surface itself, which fills the cells around it.
    const glm::vec3 start = place + normal * (kCellM * 2.0F);
    float light = 0.0F;
    float all = 0.0F;
    for (const glm::vec3& direction : directions()) {
        const float facing = glm::dot(direction, normal);
        if (facing < 0.05F) {
            continue;
        }
        all += facing;
        bool open = true;
        float along = kCellM * 0.5F;
        while (along < kReachM && open) {
            open = !solid(start + direction * along);
            along += std::max(kCellM, along * 0.12F);
        }
        light += open ? facing : 0.0F;
    }
    return all > 0.0F ? light / all : 1.0;
}

void SkyLight::shade(core::MeshData& mesh) {
    // Many vertices share a place: the corners of one face, and all the strokes of a word.
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const glm::ivec3 place(glm::floor((mesh.positions[i] - low_m_) / 0.004F));
        const glm::ivec3 way(glm::round(mesh.normals[i] * 4.0F));
        const auto key = [](int value, int bits) {
            return static_cast<std::uint64_t>(value) & ((1ULL << bits) - 1);
        };
        const std::uint64_t code = key(place.x, 16) | key(place.y, 16) << 16U | key(place.z, 16) << 32U |
                                   key(way.x, 4) << 48U | key(way.y, 4) << 52U | key(way.z, 4) << 56U;
        const auto [entry, fresh] = known_.try_emplace(code, 0.0F);
        if (fresh) {
            // Light that bounces off the sides never leaves a corner quite black.
            double light = at(mesh.positions[i], mesh.normals[i]);
            if (light < 0.3) { // Some thin sheets face away from the side that is seen.
                light = std::max(light, at(mesh.positions[i], -mesh.normals[i]));
            }
            entry->second = static_cast<float>(0.25 + 0.75 * std::sqrt(light));
        }
        mesh.uvs[i].y = entry->second;
    }
}

core::MeshData divided(const core::MeshData& mesh, float longest_edge_m) {
    core::MeshData result = mesh;
    for (int round = 0; round < 8; ++round) {
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> middles;
        std::vector<std::uint32_t> indices;
        indices.reserve(result.indices.size());
        const auto middle = [&](std::uint32_t a, std::uint32_t b) -> std::uint32_t {
            if (glm::distance(result.positions[a], result.positions[b]) <= longest_edge_m) {
                return a;
            }
            const auto [entry, fresh] = middles.try_emplace(std::minmax(a, b), 0U);
            if (fresh) {
                entry->second = static_cast<std::uint32_t>(result.positions.size());
                result.positions.push_back((result.positions[a] + result.positions[b]) * 0.5F);
                result.normals.push_back(glm::normalize(result.normals[a] + result.normals[b]));
                result.uvs.push_back((result.uvs[a] + result.uvs[b]) * 0.5F);
                result.colors.push_back(result.colors[a]);
            }
            return entry->second;
        };
        for (std::size_t i = 0; i + 2 < result.indices.size(); i += 3) {
            std::array<std::uint32_t, 3> corner{result.indices[i], result.indices[i + 1],
                                                result.indices[i + 2]};
            std::array<std::uint32_t, 3> mid{};
            int cut = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                mid.at(k) = middle(corner.at(k), corner.at((k + 1) % 3));
                cut += mid.at(k) != corner.at(k) ? 1 : 0;
            }
            const auto add = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
                indices.insert(indices.end(), {a, b, c});
            };
            if (cut == 0) {
                add(corner[0], corner[1], corner[2]);
                continue;
            }
            if (cut == 3) {
                add(corner[0], mid[0], mid[2]);
                add(mid[0], corner[1], mid[1]);
                add(mid[2], mid[1], corner[2]);
                add(mid[0], mid[1], mid[2]);
                continue;
            }
            // Turn it until the first edge is cut and, with two cuts, the second as well.
            while (mid[0] == corner[0] || (cut == 2 && mid[1] == corner[1])) {
                std::ranges::rotate(corner, corner.begin() + 1);
                std::ranges::rotate(mid, mid.begin() + 1);
            }
            if (cut == 1) {
                add(corner[0], mid[0], corner[2]);
                add(mid[0], corner[1], corner[2]);
            } else {
                add(mid[0], corner[1], mid[1]);
                add(corner[0], mid[0], mid[1]);
                add(corner[0], mid[1], corner[2]);
            }
        }
        result.indices = std::move(indices);
        if (middles.empty()) {
            break;
        }
    }
    return result;
}

SolidAndFlat separated(const core::MeshData& mesh) {
    SolidAndFlat result;
    constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> moved(mesh.positions.size(), kNone);
    for (std::size_t i = 0; i < mesh.indices.size(); ++i) {
        const std::uint32_t vertex = mesh.indices[i];
        core::MeshData& target = casts_shadow(mesh, vertex) ? result.solid : result.flat;
        if (moved[vertex] == kNone) {
            moved[vertex] = static_cast<std::uint32_t>(target.positions.size());
            target.positions.push_back(mesh.positions[vertex]);
            target.normals.push_back(mesh.normals[vertex]);
            target.uvs.push_back(mesh.uvs[vertex]);
            target.colors.push_back(mesh.colors[vertex]);
        }
        target.indices.push_back(moved[vertex]);
    }
    return result;
}

} // namespace circuit::game
