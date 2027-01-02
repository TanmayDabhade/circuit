#pragma once

#include "engine/rendering/night_lights.h"

#include <array>
#include <cstddef>
#include <glm/vec3.hpp>
#include <optional>

namespace circuit::rendering {

/// Clear-sky light computed from the scattering properties of air, in photometric units, from noon to night.
///
/// Light scattered once is integrated through Rayleigh, aerosol and ozone layers over a spherical Earth,
/// which shades the air below the sun's horizon after sunset. Light scattered a second time is approximated
/// as arriving equally from all directions. Higher orders are left out, so the sky is slightly darker than a
/// real one, mostly at low sun. Without a sun the natural glow of the night sky remains; see MoonlitSky for
/// the moon.
class SkyModel {
public:
    /// `to_sun` is a unit vector in the render frame (+Y up). It may point below the horizon.
    explicit SkyModel(const glm::vec3& to_sun);

    /// Luminance in cd/m2 seen from the ground in a unit direction. Below the horizon this is lit ground.
    glm::vec3 luminance(const glm::vec3& direction) const;

    /// Direct sunlight arriving at the ground on a surface facing the sun, in lux per colour channel.
    glm::vec3 sun_illuminance() const;

    /// Light from sun and sky on level ground, in lux per colour channel.
    glm::vec3 ground_illuminance() const;

private:
    /// Values by altitude and by the sine of the sun's elevation there.
    template <std::size_t kAltitudes, std::size_t kSuns>
    using Table = std::array<std::array<glm::vec3, kSuns>, kAltitudes>;

    glm::vec3 sunlight_at(float altitude_m, float sun_up) const;
    glm::vec3 mean_luminance_at(float altitude_m, float sun_up) const;
    /// Light arriving at a point `altitude_m` above the ground from a direction.
    glm::vec3 integrate(float altitude_m, const glm::vec3& direction, const glm::vec3& to_sun) const;

    glm::vec3 to_sun_;
    Table<64, 64> sunlight_{};        ///< Direct sunlight, attenuated, in lux.
    Table<32, 48> mean_luminance_{};  ///< Once-scattered light averaged over all directions, in cd/m2.
    glm::vec3 sky_illuminance_{0.0F}; ///< From the sky alone on level ground, in lux.
};

/// The sky of the sun, and at night that of the moon too, which scatters light in the same way.
class MoonlitSky {
public:
    MoonlitSky(const glm::vec3& to_sun, const Moonlight& moon);

    glm::vec3 luminance(const glm::vec3& direction) const;
    /// Direct light of the sun or, without it, of the moon, and where it comes from.
    glm::vec3 direct_illuminance() const;
    const glm::vec3& to_light() const { return to_light_; }
    glm::vec3 ground_illuminance() const;

private:
    SkyModel sun_;
    std::optional<SkyModel> moon_; ///< Lit by a moon as bright as the sun.
    float moon_share_ = 0.0F;      ///< How much weaker the moon really is.
    glm::vec3 to_light_;
};

/// How much longer than in daylight to expose a scene with this much light on level ground. 1 in daylight.
/// Later the picture gets darker, but far more slowly than the light does, as it does to an adapted eye.
float exposure_gain(float ground_illuminance_lux);

} // namespace circuit::rendering
