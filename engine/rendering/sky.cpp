#include "engine/rendering/sky.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>
#include <numbers>

namespace circuit::rendering {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kEarthRadiusM = 6'371'000.0F;
constexpr float kAtmosphereDepthM = 100'000.0F;
constexpr float kSolarIlluminanceLux = 128'000.0F; ///< Above the atmosphere.
constexpr float kGroundAlbedo = 0.18F;

// Coefficients per metre at sea level for red, green and blue, from Hillaire 2020 ("A Scalable and Production
// Ready Sky and Atmosphere Rendering Technique", table 1).
const glm::vec3 kRayleigh(5.802e-6F, 13.558e-6F, 33.1e-6F);
constexpr float kRayleighScaleHeightM = 8000.0F;
constexpr float kAerosolScattering = 3.996e-6F;
constexpr float kAerosolExtinction = 8.396e-6F;
constexpr float kAerosolScaleHeightM = 1200.0F;
constexpr float kAerosolAsymmetry = 0.8F;
const glm::vec3 kOzone(0.650e-6F, 1.881e-6F, 0.085e-6F);

struct Medium {
    float rayleigh;
    float aerosol;
    float ozone;
};

Medium density_at(float altitude_m) {
    return {std::exp(-altitude_m / kRayleighScaleHeightM), std::exp(-altitude_m / kAerosolScaleHeightM),
            std::max(0.0F, 1.0F - std::abs(altitude_m - 25'000.0F) / 15'000.0F)};
}

glm::vec3 extinction(const Medium& medium) {
    return kRayleigh * medium.rayleigh + glm::vec3(kAerosolExtinction * medium.aerosol) +
           kOzone * medium.ozone;
}

/// Altitude after travelling `distance_m` along a ray that starts at `altitude_m` with vertical component
/// `up`. Written to avoid subtracting two Earth radii in single precision.
float altitude_along(float altitude_m, float up, float distance_m) {
    const float start = kEarthRadiusM + altitude_m;
    const float rise = distance_m * (distance_m + 2.0F * start * up) / start;
    return altitude_m + rise / (1.0F + std::sqrt(std::max(0.0F, 1.0F + rise / start)));
}

/// Distance to a shell `target_m` above the ground, for a start inside it.
float distance_to_altitude(float altitude_m, float up, float target_m) {
    const float start = kEarthRadiusM + altitude_m;
    const float climb = target_m - altitude_m;
    const float b = start * up;
    return -b + std::sqrt(b * b + climb * (2.0F * start + climb));
}

/// Distance to the ground, or -1 if the ray misses it.
float distance_to_ground(float altitude_m, float up) {
    const float b = (kEarthRadiusM + altitude_m) * up;
    const float c = altitude_m * (2.0F * kEarthRadiusM + altitude_m);
    const float discriminant = b * b - c;
    if (up >= 0.0F || discriminant < 0.0F) {
        return -1.0F;
    }
    return c / (std::sqrt(discriminant) - b);
}

} // namespace

SkyModel::SkyModel(const glm::vec3& to_sun) : to_sun_(to_sun) {
    constexpr int kSteps = 48;
    for (int i = 0; i < kAltitudeSamples; ++i) {
        const float altitude =
            kAtmosphereDepthM * static_cast<float>(i) / static_cast<float>(kAltitudeSamples - 1);
        const float length = distance_to_altitude(altitude, to_sun.y, kAtmosphereDepthM);
        glm::vec3 optical_depth(0.0F);
        float previous = 0.0F;
        for (int step = 1; step <= kSteps; ++step) {
            // Squaring puts the short steps low down, where the air is dense.
            const float fraction = static_cast<float>(step) / static_cast<float>(kSteps);
            const float distance = length * fraction * fraction;
            const float middle = (previous + distance) / 2.0F;
            optical_depth +=
                extinction(density_at(altitude_along(altitude, to_sun.y, middle))) * (distance - previous);
            previous = distance;
        }
        sunlight_[static_cast<std::size_t>(i)] = kSolarIlluminanceLux * glm::exp(-optical_depth);
    }

    // Directions spread evenly over the sphere (a Fibonacci spiral). mean_luminance_ is still zero while this
    // runs, so integrate() returns once-scattered light only.
    constexpr int kDirections = 64;
    AltitudeTable mean{};
    for (int i = 0; i < kAltitudeSamples; ++i) {
        const float altitude =
            kAtmosphereDepthM * static_cast<float>(i) / static_cast<float>(kAltitudeSamples - 1);
        for (int k = 0; k < kDirections; ++k) {
            const float y = 1.0F - (static_cast<float>(k) + 0.5F) * 2.0F / static_cast<float>(kDirections);
            const float angle = static_cast<float>(k) * kPi * (3.0F - std::sqrt(5.0F));
            const float radius = std::sqrt(1.0F - y * y);
            mean[static_cast<std::size_t>(i)] +=
                integrate(altitude, {radius * std::cos(angle), y, radius * std::sin(angle)}) /
                static_cast<float>(kDirections);
        }
    }
    mean_luminance_ = mean;
}

glm::vec3 SkyModel::lookup(const AltitudeTable& table, float altitude_m) {
    const float position = std::clamp(altitude_m / kAtmosphereDepthM, 0.0F, 1.0F) * (kAltitudeSamples - 1);
    const auto lower =
        std::min(static_cast<std::size_t>(position), static_cast<std::size_t>(kAltitudeSamples - 2));
    return glm::mix(table[lower], table[lower + 1], position - static_cast<float>(lower));
}

glm::vec3 SkyModel::integrate(float altitude_m, const glm::vec3& direction) const {
    constexpr int kSteps = 32;
    const float cos_angle = glm::dot(direction, to_sun_);
    const float rayleigh_phase = 3.0F / (16.0F * kPi) * (1.0F + cos_angle * cos_angle);
    constexpr float kSquare = kAerosolAsymmetry * kAerosolAsymmetry;
    const float aerosol_phase =
        (1.0F - kSquare) /
        (4.0F * kPi * std::pow(1.0F + kSquare - 2.0F * kAerosolAsymmetry * cos_angle, 1.5F));

    const float ground = distance_to_ground(altitude_m, direction.y);
    const bool hits_ground = ground >= 0.0F;
    const float length =
        hits_ground ? ground : distance_to_altitude(altitude_m, direction.y, kAtmosphereDepthM);

    glm::vec3 result(0.0F);
    glm::vec3 optical_depth(0.0F);
    float previous = 0.0F;
    for (int step = 1; step <= kSteps; ++step) {
        const float fraction = static_cast<float>(step) / static_cast<float>(kSteps);
        const float distance = length * fraction * fraction;
        const float altitude =
            std::max(0.0F, altitude_along(altitude_m, direction.y, (previous + distance) / 2.0F));
        const float step_length = distance - previous;
        const Medium medium = density_at(altitude);
        const glm::vec3 step_depth = extinction(medium) * step_length;
        const glm::vec3 rayleigh = kRayleigh * medium.rayleigh;
        const float aerosol = kAerosolScattering * medium.aerosol;
        const glm::vec3 scattered =
            (rayleigh * rayleigh_phase + aerosol * aerosol_phase) * sun_at_altitude(altitude) +
            (rayleigh + aerosol) * lookup(mean_luminance_, altitude);
        result += glm::exp(-(optical_depth + step_depth / 2.0F)) * scattered * step_length;
        optical_depth += step_depth;
        previous = distance;
    }
    if (hits_ground) {
        const glm::vec3 lit = sun_illuminance() * (std::max(0.0F, to_sun_.y) * kGroundAlbedo / kPi);
        result += glm::exp(-optical_depth) * lit;
    }
    return result;
}

} // namespace circuit::rendering
