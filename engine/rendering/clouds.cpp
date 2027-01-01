#include "engine/rendering/clouds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <numeric>
#include <optional>
#include <utility>

namespace circuit::rendering {
namespace {

constexpr double kEarthRadiusM = 6.371e6;

std::uint32_t scrambled(std::uint32_t x, std::uint32_t y, std::uint32_t z, std::uint32_t seed) {
    std::uint32_t h = seed * 0x9E3779B9U ^ x * 0x85EBCA6BU ^ y * 0xC2B2AE35U ^ z * 0x27D4EB2FU;
    h ^= h >> 15U;
    h *= 0x2C1B3C6DU;
    h ^= h >> 12U;
    h *= 0x297A2D39U;
    return h ^ h >> 15U;
}

float unit(std::uint32_t h) {
    return static_cast<float>(h & 0xFFFFU) / 65535.0F;
}

glm::vec3 point_in(const glm::ivec3& cell, int period, std::uint32_t seed) {
    const auto at = [period](int value) { return static_cast<std::uint32_t>((value + period) % period); };
    const std::uint32_t h = scrambled(at(cell.x), at(cell.y), at(cell.z), seed);
    return {unit(h), unit(h >> 8U), unit(scrambled(h, 1, 2, 3))};
}

/// 1 at scattered points, falling to 0 between them: round heaps. Repeats after `period` cells.
float heaps(const glm::vec3& place, int period, std::uint32_t seed) {
    const glm::vec3 cell = glm::floor(place);
    const glm::ivec3 whole(cell);
    const glm::vec3 within = place - cell;
    float nearest = 1.0F; // Squared distance.
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                const glm::ivec3 step(x, y, z);
                const glm::vec3 away = glm::vec3(step) + point_in(whole + step, period, seed) - within;
                nearest = std::min(nearest, glm::dot(away, away));
            }
        }
    }
    return 1.0F - std::sqrt(nearest);
}

/// Smooth noise, 0 to 1. Repeats after `period` cells.
float smooth_noise(const glm::vec3& place, int period, std::uint32_t seed) {
    const glm::vec3 cell = glm::floor(place);
    const glm::ivec3 whole(cell);
    glm::vec3 f = place - cell;
    f = f * f * f * (f * (f * 6.0F - 15.0F) + 10.0F);
    const auto at = [&](int x, int y, int z) {
        return point_in(whole + glm::ivec3(x, y, z), period, seed).x;
    };
    const auto along_x = [&](int y, int z) { return std::lerp(at(0, y, z), at(1, y, z), f.x); };
    return std::lerp(std::lerp(along_x(0, 0), along_x(1, 0), f.y),
                     std::lerp(along_x(0, 1), along_x(1, 1), f.y), f.z);
}

std::uint8_t byte(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

/// Uses the whole range from 0 to 1, but for one value in 50 at each end.
std::vector<float> stretched(std::vector<float> values) {
    std::vector<float> sorted = values;
    std::ranges::sort(sorted);
    const float low = sorted[sorted.size() / 50];
    const float high = sorted[sorted.size() - 1 - sorted.size() / 50];
    for (float& value : values) {
        value = std::clamp((value - low) / (high - low), 0.0F, 1.0F);
    }
    return values;
}

/// Where a ray crosses a height, over ground that falls away as distance^2 / 2R. None if it never does.
std::optional<std::pair<double, double>> crossings(double height_m, double up, double crossed_m) {
    const double a = std::max((1.0 - up * up) / (2.0 * kEarthRadiusM), 1e-12);
    const double c = height_m - crossed_m;
    const double inside = up * up - 4.0 * a * c;
    if (inside < 0.0) {
        return std::nullopt;
    }
    const double q = -0.5 * (up + std::copysign(std::sqrt(inside), up));
    const double first = q / a;
    const double second = q == 0.0 ? 0.0 : c / q;
    return std::pair{std::min(first, second), std::max(first, second)};
}

} // namespace

std::vector<glm::u8vec4> cloud_map(std::size_t size) {
    std::vector<float> field(size * size);
    std::vector<float> growth(size * size);
    for (std::size_t row = 0; row < size; ++row) {
        for (std::size_t column = 0; column < size; ++column) {
            const glm::vec3 at((static_cast<float>(column) + 0.5F) / static_cast<float>(size), 0.0F,
                               (static_cast<float>(row) + 0.5F) / static_cast<float>(size));
            const auto noise = [&](int cells, std::uint32_t seed) {
                return smooth_noise(at * static_cast<float>(cells), cells, seed);
            };
            const auto heap = [&](int cells, std::uint32_t seed) {
                return heaps(at * static_cast<float>(cells), cells, seed);
            };
            const std::size_t i = row * size + column;
            // Regions of 11 km with more and with fewer clouds, and in them clouds 1 to 3 km wide.
            field[i] = 0.55F * noise(6, 1) + 0.35F * noise(13, 2) + 0.75F * heap(24, 3) +
                       0.35F * heap(52, 4) + 0.15F * noise(110, 5);
            growth[i] = 0.6F * noise(9, 6) + 0.4F * heap(20, 7);
        }
    }
    std::vector<std::size_t> order(field.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::sort(order, {}, [&field](std::size_t i) { return field[i]; });
    std::vector<glm::u8vec4> map(field.size());
    for (std::size_t rank = 0; rank < order.size(); ++rank) {
        const std::size_t i = order[rank];
        map[i] = {byte(static_cast<float>(rank) / static_cast<float>(order.size() - 1)), byte(growth[i]), 0,
                  255};
    }
    return map;
}

std::vector<glm::u8vec2> cloud_billows(std::size_t size) {
    std::vector<float> coarse;
    std::vector<float> fine;
    coarse.reserve(size * size * size);
    fine.reserve(size * size * size);
    for (std::size_t z = 0; z < size; ++z) {
        for (std::size_t y = 0; y < size; ++y) {
            for (std::size_t x = 0; x < size; ++x) {
                const glm::vec3 at = (glm::vec3(x, y, z) + 0.5F) / static_cast<float>(size);
                const auto heap = [&](int cells, std::uint32_t seed) {
                    return heaps(at * static_cast<float>(cells), cells, seed);
                };
                coarse.push_back(0.5F * heap(3, 11) + 0.28F * heap(7, 12) + 0.16F * heap(14, 13) +
                                 0.2F * smooth_noise(at * 3.0F, 3, 14));
                fine.push_back(0.6F * heap(6, 15) + 0.4F * heap(13, 16));
            }
        }
    }
    const std::vector<float> first = stretched(std::move(coarse));
    const std::vector<float> second = stretched(std::move(fine));
    std::vector<glm::u8vec2> cube(first.size());
    for (std::size_t i = 0; i < cube.size(); ++i) {
        cube[i] = {byte(first[i]), byte(second[i])};
    }
    return cube;
}

RaySpan ray_through_layer(double height_m, double up, const CloudLayer& layer) {
    const auto top = crossings(height_m, up, layer.top_m);
    if (!top) {
        return {};
    }
    const double enters = std::max(top->first, 0.0);
    const auto base = crossings(height_m, up, layer.base_m);
    if (!base) {
        return {enters, top->second};
    }
    if (enters < base->first) { // From above, until it goes down through the base.
        return {enters, std::min(base->first, top->second)};
    }
    return {std::max(enters, base->second), top->second};
}

} // namespace circuit::rendering
