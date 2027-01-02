#include "game/night_sky.h"

#include "engine/core/file.h"
#include "world/moon_position.h"
#include "world/sun_position.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <sstream>
#include <string>

namespace circuit::game {
namespace {

/// Filament draws no haze over what is farther than 5,000 km: see kHazeCutOffM in renderer.cpp. The light
/// that the air takes is worked out here instead.
constexpr float kFarM = 6e6F;

constexpr double kMoonRadiusRad = 0.00452; ///< 31 minutes of arc across.
/// The glare around the moon reaches this many times as far as the moon.
constexpr double kGlare = 9.0;

/// Share of the light that gets through the air, for red, green and blue. The path through the air is that of
/// Kasten and Young, 1989; 0.10, 0.16 and 0.28 magnitudes are usual at sea level with the sun overhead.
glm::dvec3 through_air(double up) {
    const double elevation_deg = glm::degrees(std::asin(std::clamp(up, 0.0, 1.0)));
    const double airs = 1.0 / (up + 0.50572 * std::pow(elevation_deg + 6.07995, -1.6364));
    return glm::pow(glm::dvec3(10.0), -0.4 * airs * glm::dvec3(0.10, 0.16, 0.28));
}

/// By eye, paler than the colours that photographs bring out.
glm::dvec3 star_colour(double b_minus_v) {
    constexpr glm::dvec3 kBlue(0.72, 0.84, 1.0);
    constexpr glm::dvec3 kOrange(1.0, 0.76, 0.52);
    return b_minus_v < 0.5 ? glm::mix(kBlue, glm::dvec3(1.0), std::clamp(b_minus_v / 0.5, 0.0, 1.0))
                           : glm::mix(glm::dvec3(1.0), kOrange, std::clamp(b_minus_v - 0.5, 0.0, 1.0));
}

constexpr std::array<glm::vec2, 4> kCorners{{{-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}}};

void close_square(rendering::EffectMesh& mesh) {
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size() - 4);
    for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
        mesh.indices.push_back(first + corner);
    }
}

void add_moon(rendering::EffectMesh& mesh, const SkyView& view) {
    // As one sees it with the celestial north pole up.
    const glm::dvec3 pole = view.render_from_stars * glm::dvec3(0.0, 0.0, 1.0);
    const glm::dvec3 right = glm::normalize(glm::cross(view.to_moon, pole));
    const glm::dvec3 up = glm::cross(right, view.to_moon);
    const glm::vec4 sun(glm::dot(view.to_sun, right), glm::dot(view.to_sun, up),
                        -glm::dot(view.to_sun, view.to_moon), 0.0);
    const double lux = world::moon_illuminance_lux(view.to_sun, view.to_moon);
    const double luminance = lux / (std::numbers::pi * kMoonRadiusRad * kMoonRadiusRad);
    const glm::vec4 light(glm::vec3(luminance * through_air(view.to_moon.y)), 1.0F);
    for (const glm::vec2& corner : kCorners) {
        const glm::dvec2 at = kGlare * glm::dvec2(corner);
        const glm::dvec3 direction = view.to_moon + std::tan(kMoonRadiusRad) * (at.x * right + at.y * up);
        mesh.vertices.push_back({.position_m = glm::vec3(0.0F),
                                 .a = glm::vec4(glm::vec3(direction), kFarM),
                                 .b = light,
                                 .c = glm::vec4(glm::vec2(at), 0.0F, 0.0F),
                                 .d = sun});
    }
    close_square(mesh);
}

} // namespace

core::Result<std::vector<Star>> load_stars(const std::filesystem::path& file) {
    const auto bytes = core::read_file(file);
    if (!bytes) {
        return bytes.error();
    }
    std::istringstream text(std::string(bytes.value().begin(), bytes.value().end()));
    std::vector<Star> stars;
    std::string line;
    for (int number = 1; std::getline(text, line); ++number) {
        if (line.empty() || line.front() == '#') {
            continue;
        }
        std::istringstream words(line);
        words.imbue(std::locale::classic());
        double ascension_deg = 0.0;
        double declination_deg = 0.0;
        Star star;
        if (!(words >> ascension_deg >> declination_deg >> star.magnitude >> star.colour)) {
            return core::Error{std::format("{}:{}: not four numbers", core::to_utf8(file), number)};
        }
        const double ascension = glm::radians(ascension_deg);
        const double declination = glm::radians(declination_deg);
        star.direction = {std::cos(declination) * std::cos(ascension),
                          std::cos(declination) * std::sin(ascension), std::sin(declination)};
        stars.push_back(star);
    }
    if (stars.empty()) {
        return core::Error{std::format("{} has no stars", core::to_utf8(file))};
    }
    return stars;
}

SkyView sky_view(const glm::dmat3& render_from_ecef, std::chrono::sys_seconds utc) {
    return {glm::normalize(render_from_ecef * world::ecef_direction_to_sun(utc)),
            glm::normalize(render_from_ecef * world::ecef_direction_to_moon(utc)),
            render_from_ecef * world::ecef_from_stars(utc)};
}

rendering::EffectMesh night_sky_mesh(const std::vector<Star>& stars, const SkyView& view) {
    rendering::EffectMesh mesh;
    // From high up one sees a little below the level horizon, but there the air swallows them.
    if (view.to_sun.y < 0.0) {
        for (const Star& star : stars) {
            const glm::dvec3 direction = view.render_from_stars * star.direction;
            if (direction.y <= 0.0) {
                continue;
            }
            const double lux = std::pow(10.0, -0.4 * (star.magnitude + 14.18));
            // In microlux: single precision on the GPU may be half precision.
            const glm::vec4 light(glm::vec3(1e6 * lux * star_colour(star.colour) * through_air(direction.y)),
                                  0.0F);
            for (const glm::vec2& corner : kCorners) {
                mesh.vertices.push_back({.position_m = glm::vec3(0.0F),
                                         .a = glm::vec4(glm::vec3(direction), kFarM),
                                         .b = light,
                                         .c = glm::vec4(corner, 0.0F, 0.0F),
                                         .d = glm::vec4(0.0F)});
            }
            close_square(mesh);
        }
    }
    if (view.to_moon.y > 0.0) {
        add_moon(mesh, view);
    }
    return mesh;
}

} // namespace circuit::game
