#include "game/rain.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace circuit::game {
namespace {

constexpr double kBoxM = 26.0;
/// Of drops 2 mm wide: Gunn and Kinzer, The terminal velocity of fall for water droplets, 1949.
constexpr double kFallM_s = 6.5;
/// What the eye takes together into one streak. Estimated.
constexpr double kSeenTogetherS = 0.02;
constexpr double kLongestM = 4.0;
/// A camera does not fly faster. It jumps.
constexpr double kFastestM_s = 900.0;

} // namespace

Rain::Rain(std::size_t drops) {
    // The generator of Park and Miller, always from the same start, so that every picture can be made again.
    std::uint64_t last = 1;
    const auto next = [&last] {
        constexpr std::uint64_t kModulus = 2147483647;
        last = last * 48271 % kModulus;
        return kBoxM * static_cast<double>(last) / static_cast<double>(kModulus);
    };
    places_.reserve(drops);
    for (std::size_t i = 0; i < drops; ++i) {
        const double x = next();
        const double y = next();
        places_.emplace_back(x, y, next());
    }
}

void Rain::update(double elapsed_s, const glm::dvec3& eye_ecef_m, const glm::dvec3& wind_m_s) {
    glm::dvec3 eye_m_s(0.0);
    if (const auto& before = eye_ecef_m_; before && elapsed_s > 0.0) {
        const simulation::LocalFrame here(simulation::geodetic_from_ecef(eye_ecef_m));
        eye_m_s = here.vector_to_local(eye_ecef_m - *before) / elapsed_s;
        if (glm::length(eye_m_s) > kFastestM_s) {
            eye_m_s = glm::dvec3(0.0);
        }
    }
    if (elapsed_s > 0.0 || !eye_ecef_m_) {
        eye_ecef_m_ = eye_ecef_m;
        passing_m_s_ = wind_m_s - glm::dvec3(0.0, kFallM_s, 0.0) - eye_m_s;
    }
    moved_m_ = glm::mod(moved_m_ + passing_m_s_ * elapsed_s, kBoxM);
}

rendering::EffectMesh Rain::mesh(const simulation::LocalFrame& frame, double amount, double nearest_m) const {
    rendering::EffectMesh mesh;
    const auto shown =
        static_cast<std::size_t>(std::clamp(amount, 0.0, 1.0) * static_cast<double>(places_.size()));
    const double speed_m_s = glm::length(passing_m_s_);
    if (shown == 0 || !eye_ecef_m_ || speed_m_s <= 0.0) {
        return mesh;
    }
    const glm::dvec3 eye_m = frame.position_to_local(*eye_ecef_m_);
    const glm::dvec3 way = passing_m_s_ / speed_m_s;
    const double half_m = 0.5 * std::min(speed_m_s * kSeenTogetherS, kLongestM);
    mesh.vertices.reserve(4 * shown);
    mesh.indices.reserve(6 * shown);
    for (std::size_t i = 0; i < shown; ++i) {
        const glm::dvec3 from_eye = glm::mod(places_[i] + moved_m_, kBoxM) - kBoxM / 2.0;
        // The nearest point of the streak decides.
        const double along = std::clamp(-glm::dot(from_eye, way), -half_m, half_m);
        const double away_m = glm::length(from_eye + along * way);
        const double fades = 1.0 - glm::smoothstep(0.32 * kBoxM, 0.5 * kBoxM, away_m);
        const glm::dvec3 side = glm::cross(way, from_eye);
        const double side_length = glm::length(side);
        if (away_m < nearest_m || fades <= 0.0 || side_length < 1e-6) {
            continue;
        }
        // Never thinner than about a pixel, or it would glitter; then it is fainter instead.
        constexpr double kDropM = 0.002;
        const double width_m = std::max(kDropM, 0.0011 * away_m);
        const glm::dvec3 across = side * (0.5 * width_m / side_length);
        const auto strength = static_cast<float>(fades * std::sqrt(kDropM / width_m));
        const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
        for (const auto& [end, edge] :
             std::array<std::array<double, 2>, 4>{{{-1.0, -1.0}, {-1.0, 1.0}, {1.0, -1.0}, {1.0, 1.0}}}) {
            rendering::EffectVertex corner;
            corner.position_m = glm::vec3(eye_m + from_eye + end * half_m * way + edge * across);
            corner.a = {static_cast<float>(end), static_cast<float>(edge), strength, 0.0F};
            mesh.vertices.push_back(corner);
        }
        for (const std::uint32_t corner : {0U, 1U, 2U, 1U, 3U, 2U}) {
            mesh.indices.push_back(first + corner);
        }
    }
    return mesh;
}

} // namespace circuit::game
