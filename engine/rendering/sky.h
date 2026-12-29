#pragma once

#include <array>
#include <glm/vec3.hpp>

namespace circuit::rendering {

/// Clear-sky light computed from the scattering properties of air, in photometric units.
///
/// Light scattered once is integrated through Rayleigh, aerosol and ozone layers over a spherical Earth.
/// Light scattered a second time is approximated as arriving equally from all directions. Higher orders are
/// left out, so the sky is slightly darker than a real one, mostly at low sun.
class SkyModel {
public:
    /// `to_sun` is a unit vector in the render frame (+Y up).
    explicit SkyModel(const glm::vec3& to_sun);

    /// Luminance in cd/m2 seen from the ground in a unit direction. Below the horizon this is sunlit ground.
    glm::vec3 luminance(const glm::vec3& direction) const { return integrate(2.0F, direction); }

    /// Direct sunlight arriving at the ground on a surface facing the sun, in lux per colour channel.
    glm::vec3 sun_illuminance() const { return sun_at_altitude(0.0F); }

private:
    static constexpr int kAltitudeSamples = 64;

    using AltitudeTable = std::array<glm::vec3, kAltitudeSamples>;

    static glm::vec3 lookup(const AltitudeTable& table, float altitude_m);
    glm::vec3 sun_at_altitude(float altitude_m) const { return lookup(sunlight_, altitude_m); }
    /// Light arriving at a point `altitude_m` above the ground from a direction.
    glm::vec3 integrate(float altitude_m, const glm::vec3& direction) const;

    glm::vec3 to_sun_;
    AltitudeTable sunlight_{};       ///< Direct sunlight, attenuated, in lux.
    AltitudeTable mean_luminance_{}; ///< Once-scattered light averaged over all directions, in cd/m2.
};

} // namespace circuit::rendering
