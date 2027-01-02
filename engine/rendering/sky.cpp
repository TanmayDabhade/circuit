#include "engine/rendering/sky.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>
#include <numbers>
#include <utility>

namespace circuit::rendering {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kEarthRadiusM = 6'371'000.0F;
constexpr float kAtmosphereDepthM = 100'000.0F;
constexpr float kSolarIlluminanceLux = 128'000.0F; ///< Above the atmosphere.
constexpr float kGroundAlbedo = 0.18F;
/// A moonless sky far from towns, about 22 magnitudes per square arcsecond.
constexpr float kNightSkyLuminance = 1.7e-4F;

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

/// Sine of the elevation of the horizon, seen from above the ground: zero or negative.
float horizon_up(float altitude_m) {
    const float radius = kEarthRadiusM + altitude_m;
    return -std::sqrt(altitude_m * (2.0F * kEarthRadiusM + altitude_m)) / radius;
}

float altitude_of_sample(std::size_t index, std::size_t count) {
    return kAtmosphereDepthM * static_cast<float>(index) / static_cast<float>(count - 1);
}

/// The table of scattered light covers the sun from 20.5 degrees below the horizon, where the last of it is
/// far below the glow of the night sky, to the zenith. Samples are closest around the horizon.
constexpr float kLowestSunUp = -0.35F;
constexpr float kHorizonSample = 0.4F;

float sun_up_of(float position) {
    const float offset = position - kHorizonSample;
    const float share = offset / (offset < 0.0F ? kHorizonSample : 1.0F - kHorizonSample);
    return share * share * (offset < 0.0F ? kLowestSunUp : 1.0F);
}

float position_of(float sun_up) {
    return sun_up < 0.0F ? kHorizonSample * (1.0F - std::sqrt(std::min(sun_up / kLowestSunUp, 1.0F)))
                         : kHorizonSample + (1.0F - kHorizonSample) * std::sqrt(std::min(sun_up, 1.0F));
}

/// `row` and `column` are positions from 0 to 1.
template <typename Table> glm::vec3 lookup(const Table& table, float row, float column) {
    const auto split = [](float position, std::size_t count) {
        const float scaled = std::clamp(position, 0.0F, 1.0F) * static_cast<float>(count - 1);
        const auto lower = std::min(static_cast<std::size_t>(scaled), count - 2);
        return std::pair(lower, scaled - static_cast<float>(lower));
    };
    const auto [i, down] = split(row, table.size());
    const auto [j, across] = split(column, table[0].size());
    return glm::mix(glm::mix(table[i][j], table[i][j + 1], across),
                    glm::mix(table[i + 1][j], table[i + 1][j + 1], across), down);
}

/// Direction `index` of `count` spread evenly over the sphere (a Fibonacci spiral).
glm::vec3 spread_direction(int index, int count) {
    const float y = 1.0F - (static_cast<float>(index) + 0.5F) * 2.0F / static_cast<float>(count);
    const float angle = static_cast<float>(index) * kPi * (3.0F - std::sqrt(5.0F));
    const float radius = std::sqrt(1.0F - y * y);
    return {radius * std::cos(angle), y, radius * std::sin(angle)};
}

} // namespace

SkyModel::SkyModel(const glm::vec3& to_sun) : to_sun_(to_sun) {
    constexpr int kSteps = 48;
    for (std::size_t i = 0; i < sunlight_.size(); ++i) {
        const float altitude = altitude_of_sample(i, sunlight_.size());
        const float lowest = horizon_up(altitude);
        for (std::size_t j = 0; j < sunlight_[i].size(); ++j) {
            // From the horizon up, closest there, where the path through the air changes fastest.
            const float share = static_cast<float>(j) / static_cast<float>(sunlight_[i].size() - 1);
            const float up = lowest + (1.0F - lowest) * share * share;
            const float length = distance_to_altitude(altitude, up, kAtmosphereDepthM);
            // Where the ray comes closest to the ground. Without one, at its start.
            const float nearest = std::min(std::max(0.0F, -up * (kEarthRadiusM + altitude)), length);
            glm::vec3 optical_depth(0.0F);
            float previous = 0.0F;
            for (int step = 1; step <= kSteps; ++step) {
                // Squaring puts the short steps low down, where the air is dense.
                const float along = 2.0F * static_cast<float>(step) / static_cast<float>(kSteps) - 1.0F;
                const float distance =
                    nearest > 0.0F
                        ? nearest + along * std::abs(along) * (along < 0.0F ? nearest : length - nearest)
                        : length * (along + 1.0F) * (along + 1.0F) / 4.0F;
                const float middle = (previous + distance) / 2.0F;
                optical_depth +=
                    extinction(density_at(std::max(0.0F, altitude_along(altitude, up, middle)))) *
                    (distance - previous);
                previous = distance;
            }
            sunlight_[i][j] = kSolarIlluminanceLux * glm::exp(-optical_depth);
        }
    }

    // mean_luminance_ is still zero while this runs, so integrate() returns once-scattered light only.
    constexpr int kDirections = 32;
    auto mean = mean_luminance_;
    for (std::size_t i = 0; i < mean.size(); ++i) {
        for (std::size_t j = 0; j < mean[i].size(); ++j) {
            const float up = sun_up_of(static_cast<float>(j) / static_cast<float>(mean[i].size() - 1));
            const glm::vec3 sun(std::sqrt(1.0F - up * up), up, 0.0F);
            for (int k = 0; k < kDirections; ++k) {
                mean[i][j] +=
                    integrate(altitude_of_sample(i, mean.size()), spread_direction(k, kDirections), sun) /
                    static_cast<float>(kDirections);
            }
        }
    }
    mean_luminance_ = mean;

    constexpr int kSkyDirections = 1024;
    glm::vec3 sky(0.0F);
    for (int k = 0; k < kSkyDirections / 2; ++k) { // The upper half.
        const glm::vec3 direction = spread_direction(k, kSkyDirections);
        sky += luminance(direction) * direction.y * (4.0F * kPi / static_cast<float>(kSkyDirections));
    }
    sky_illuminance_ = sky;
}

glm::vec3 SkyModel::sunlight_at(float altitude_m, float sun_up) const {
    const float lowest = horizon_up(altitude_m);
    if (sun_up < lowest) {
        return glm::vec3(0.0F); // In the shadow of the Earth.
    }
    return lookup(sunlight_, altitude_m / kAtmosphereDepthM, std::sqrt((sun_up - lowest) / (1.0F - lowest)));
}

glm::vec3 SkyModel::mean_luminance_at(float altitude_m, float sun_up) const {
    return lookup(mean_luminance_, altitude_m / kAtmosphereDepthM, position_of(sun_up));
}

glm::vec3 SkyModel::sun_illuminance() const {
    return sunlight_at(0.0F, to_sun_.y);
}

glm::vec3 SkyModel::ground_illuminance() const {
    return sun_illuminance() * std::max(0.0F, to_sun_.y) + sky_illuminance_;
}

glm::vec3 SkyModel::luminance(const glm::vec3& direction) const {
    // Ground that is only lit by the night sky is that much darker than it.
    const float night = direction.y >= 0.0F ? kNightSkyLuminance : kNightSkyLuminance * kGroundAlbedo;
    // In the dark the eye sees no colours but a cast of blue.
    return integrate(2.0F, direction, to_sun_) + night * glm::vec3(0.75F, 0.98F, 1.35F);
}

glm::vec3 SkyModel::integrate(float altitude_m, const glm::vec3& direction, const glm::vec3& to_sun) const {
    constexpr int kSteps = 32;
    const float cos_angle = glm::dot(direction, to_sun);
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
        const float middle = (previous + distance) / 2.0F;
        const float altitude = std::max(0.0F, altitude_along(altitude_m, direction.y, middle));
        // "Up" turns along the ray: far towards the sunset the sun is still in the sky.
        const float sun_up =
            ((kEarthRadiusM + altitude_m) * to_sun.y + middle * cos_angle) / (kEarthRadiusM + altitude);
        const float step_length = distance - previous;
        const Medium medium = density_at(altitude);
        const glm::vec3 step_depth = extinction(medium) * step_length;
        const glm::vec3 rayleigh = kRayleigh * medium.rayleigh;
        const float aerosol = kAerosolScattering * medium.aerosol;
        const glm::vec3 scattered =
            (rayleigh * rayleigh_phase + aerosol * aerosol_phase) * sunlight_at(altitude, sun_up) +
            (rayleigh + aerosol) * mean_luminance_at(altitude, sun_up);
        result += glm::exp(-(optical_depth + step_depth / 2.0F)) * scattered * step_length;
        optical_depth += step_depth;
        previous = distance;
    }
    if (hits_ground) {
        const glm::vec3 light = sunlight_at(0.0F, to_sun.y) * std::max(0.0F, to_sun.y) + sky_illuminance_;
        result += glm::exp(-optical_depth) * light * (kGroundAlbedo / kPi);
    }
    return result;
}

MoonlitSky::MoonlitSky(const glm::vec3& to_sun, const Moonlight& moon) : sun_(to_sun), to_light_(to_sun) {
    // Until about half an hour after sunset the sky is so bright that the moon adds nothing.
    constexpr float kSunUp = -0.10F;
    if (to_sun.y < kSunUp && moon.to_moon.y > 0.0F && moon.lux > 0.0F) {
        moon_.emplace(moon.to_moon);
        moon_share_ = moon.lux / kSolarIlluminanceLux;
        to_light_ = moon.to_moon;
    }
}

glm::vec3 MoonlitSky::luminance(const glm::vec3& direction) const {
    return sun_.luminance(direction) + (moon_ ? moon_share_ * moon_->luminance(direction) : glm::vec3(0.0F));
}

glm::vec3 MoonlitSky::direct_illuminance() const {
    return moon_ ? moon_share_ * moon_->sun_illuminance() : sun_.sun_illuminance();
}

glm::vec3 MoonlitSky::ground_illuminance() const {
    return sun_.ground_illuminance() + (moon_ ? moon_share_ * moon_->ground_illuminance() : glm::vec3(0.0F));
}

float exposure_gain(float ground_illuminance_lux) {
    constexpr float kDaylightLux = 50'000.0F;
    // Chosen by eye on pictures of this model alone: sunset comes out two stops darker than day.
    constexpr float kAdaptation = 0.82F;
    return std::pow(kDaylightLux / std::clamp(ground_illuminance_lux, 1e-5F, kDaylightLux), kAdaptation);
}

} // namespace circuit::rendering
