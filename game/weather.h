#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <string_view>

namespace circuit::game {

enum class WindStrength { kCalm, kLight, kModerate, kStrong };

inline constexpr std::array<std::string_view, 4> kWindNames{"calm", "light", "moderate", "strong"};

inline std::string_view name_of(WindStrength strength) {
    return kWindNames.at(static_cast<std::size_t>(strength));
}

/// At 10 m above the ground, where weather stations measure.
double speed_m_s(WindStrength strength);

/// The wind and its gusts at the aircraft. The gusts are the Dryden model of MIL-F-8785C, each of the three
/// with a filter of the first order. Deterministic: the same calls give the same gusts.
///
/// Vectors are local: x east, y up, z south, and point to where the air goes.
class Wind {
public:
    /// Still air.
    Wind() = default;
    /// `from_rad` is where it blows from, clockwise from north. `rough_air_m_s` is the turbulence in the
    /// clouds of bad weather, which does not come from the ground.
    Wind(WindStrength strength, double from_rad, double rough_air_m_s = 0.0);

    /// Without gusts. It grows with the height above the ground up to 600 m.
    glm::dvec3 mean_m_s(double above_ground_m) const;
    /// Moves one simulation step on and returns the wind with its gusts. Call it once per step.
    glm::dvec3 step(double above_ground_m, double airspeed_m_s);
    /// The same gusts from the beginning.
    void restart();

    /// As the tower says it, such as "Wind 120 at 15".
    std::string report() const;

private:
    /// Average 0, standard deviation 1.
    double random();

    double speed_m_s_ = 0.0;
    double from_rad_ = 0.0;
    double rough_air_m_s_ = 0.0;
    glm::dvec3 gust_{0.0}; ///< Along the wind, up, and across it.
    std::uint32_t random_ = kSeed;
    static constexpr std::uint32_t kSeed = 0x9E3779B9U;
};

/// How strong the gusts are and how long, along and across the wind and up.
struct Turbulence {
    double level_m_s = 0.0; ///< Standard deviations.
    double up_m_s = 0.0;
    double level_scale_m = 0.0;
    double up_scale_m = 0.0;
};
Turbulence turbulence(double wind_m_s, double above_ground_m, double rough_air_m_s = 0.0);

/// Where to point the nose to fly over the ground on `course_rad`. `wind_m_s` is what blows towards the east
/// and the north; any other pair of axes will do if the course is counted from the second towards the first.
double heading_for_course(double course_rad, const glm::dvec2& wind_m_s, double airspeed_m_s);

} // namespace circuit::game
