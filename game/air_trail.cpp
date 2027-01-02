#include "game/air_trail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <numbers>

namespace circuit::game {
namespace {

constexpr double kJumpM = 400.0; ///< No source gets this far between two frames.

} // namespace

void Trail::age(double now_s) {
    while (!places_.empty() && now_s - places_.front().born_s > look_.life_s) {
        places_.pop_front();
    }
}

void Trail::end() {
    if (!places_.empty() && places_.back().strength > 0.0) {
        places_.push_back(places_.back());
        places_.back().strength = 0.0;
    }
}

void Trail::extend(double now_s, const glm::dvec3& ecef_m, double strength) {
    age(now_s);
    if (!places_.empty() && glm::distance(places_.back().ecef_m, ecef_m) > kJumpM) {
        places_.back().strength = 0.0;
        places_.push_back({ecef_m, now_s, 0.0, places_.back().along_m});
    }
    const bool none_before = places_.empty() || places_.back().strength <= 0.0;
    if (strength <= 0.0 && none_before) {
        if (!places_.empty()) {
            // The gap moves on with the source.
            if (places_.size() == 1 || places_[places_.size() - 2].strength <= 0.0) {
                places_.back() = {ecef_m, now_s, 0.0, places_.back().along_m};
            } else {
                places_.push_back({ecef_m, now_s, 0.0, places_.back().along_m});
            }
        }
        return;
    }
    if (places_.size() < 2 ||
        glm::distance(places_[places_.size() - 2].ecef_m, places_.back().ecef_m) >= look_.spacing_m) {
        const double along_m =
            places_.empty() ? 0.0 : places_.back().along_m + glm::distance(places_.back().ecef_m, ecef_m);
        places_.push_back({ecef_m, now_s, strength, along_m});
        return;
    }
    const Place& before = places_[places_.size() - 2];
    places_.back() = {ecef_m, now_s, strength, before.along_m + glm::distance(before.ecef_m, ecef_m)};
}

void Trail::draw(double now_s, const simulation::LocalFrame& frame, rendering::EffectMesh& mesh) const {
    struct Shown {
        glm::vec3 position_m;
        float radius_m;
        float density;
    };
    const auto show = [&](const Place& place) -> Shown {
        const double age_s = std::max(now_s - place.born_s, 0.0);
        const double radius_m = look_.radius_m + look_.spread_m_sqrt_s * std::sqrt(age_s);
        const double left = std::max(1.0 - age_s / look_.life_s, 0.0);
        const double formed =
            look_.appears_s > 0.0 ? std::clamp(age_s / look_.appears_s - 1.0, 0.0, 1.0) : 1.0;
        // The same water or soot in a wider trail: the depth across falls with the radius, the density with
        // its square.
        const double depth = look_.depth * place.strength * left * formed * look_.radius_m / radius_m;
        return {glm::vec3(frame.position_to_local(place.ecef_m)), static_cast<float>(radius_m),
                static_cast<float>(depth / (radius_m * std::sqrt(std::numbers::pi)))};
    };
    constexpr float kEdge = 2.1F; // Radii. There the density is 1 percent.
    constexpr double kPatternM = 4096.0;
    constexpr std::array<std::uint32_t, 36> kBox{0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                                 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    for (std::size_t i = 1; i < places_.size(); ++i) {
        const Place& old = places_[i - 1];
        const Place& young = places_[i];
        if (old.strength <= 0.0 && young.strength <= 0.0) {
            continue;
        }
        const Shown from = show(old);
        const Shown to = show(young);
        const glm::vec3 between = to.position_m - from.position_m;
        const float length_m = glm::length(between);
        if (length_m < 0.01F || from.density + to.density <= 0.0F) {
            continue;
        }
        const glm::vec3 axis = between / length_m;
        const glm::vec3 side = glm::normalize(glm::cross(
            axis, std::abs(axis.y) < 0.9F ? glm::vec3(0.0F, 1.0F, 0.0F) : glm::vec3(1.0F, 0.0F, 0.0F)));
        const glm::vec3 up = glm::cross(axis, side);
        const double whole = std::floor(old.along_m / kPatternM) * kPatternM;
        const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
        for (unsigned corner = 0; corner < 8; ++corner) {
            const Shown& end = corner < 4 ? from : to;
            const float across = kEdge * std::max(from.radius_m, to.radius_m);
            mesh.vertices.push_back({end.position_m + side * ((corner & 1U) != 0 ? across : -across) +
                                         up * ((corner & 2U) != 0 ? across : -across),
                                     glm::vec4(from.position_m, from.radius_m),
                                     glm::vec4(to.position_m, to.radius_m),
                                     {from.density, to.density, static_cast<float>(old.along_m - whole),
                                      static_cast<float>(young.along_m - whole)},
                                     glm::vec4(look_.tint, static_cast<float>(look_.ragged))});
        }
        for (const std::uint32_t index : kBox) {
            mesh.indices.push_back(first + index);
        }
    }
}

} // namespace circuit::game
