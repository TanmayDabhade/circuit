#pragma once

#include "simulation/geodesy.h"

#include <glm/vec3.hpp>
#include <optional>

namespace circuit::simulation {

enum class SurfaceKind { kTerrain, kWater, kTaxiway, kRunway, kDeck };

struct SurfaceSample {
    double height_m = 0.0;       ///< Above the ellipsoid.
    glm::dvec3 normal_ecef{0.0}; ///< Unit length, pointing out of the ground.
    SurfaceKind kind = SurfaceKind::kTerrain;
    /// Of the ground itself over the Earth. Zero on land; a ship's deck carries along what stands on it.
    glm::dvec3 velocity_ecef_m_s{0.0};
};

/// A cable across a runway or a deck that stops an aircraft by its hook. Both ends are on the ground.
struct ArrestingCable {
    glm::dvec3 from_ecef_m{0.0};
    glm::dvec3 to_ecef_m{0.0};
    /// Of the ground it lies on.
    glm::dvec3 velocity_ecef_m_s{0.0};
    /// How far over the ground an aircraft gets before it stands. The default is a BAK-12 with extended
    /// runout, 1,200 ft: docs/reference/SPEED_BRAKE_AND_HOOK.md.
    double runout_m = 1200 * 0.3048;
};

/// A catapult in a ship's deck. Its shuttle takes the nose wheel along from one end to the other.
struct Catapult {
    glm::dvec3 from_ecef_m{0.0};
    glm::dvec3 to_ecef_m{0.0};
    /// Of the deck it lies in.
    glm::dvec3 velocity_ecef_m_s{0.0};
    /// The most it can give an aircraft.
    double energy_j = 0.0;
};

/// How the simulation asks the world what is under a point. The world implements it; the simulation never
/// sees tiles, meshes or files. This is a virtual interface because the two libraries must not depend on each
/// other.
///
/// Implementations must be pure for the duration of a step: the same position gives the same answer. They are
/// called several times per step and must not allocate, block or throw.
class SurfaceQuery {
public:
    SurfaceQuery() = default;
    SurfaceQuery(const SurfaceQuery&) = default;
    SurfaceQuery& operator=(const SurfaceQuery&) = default;
    virtual ~SurfaceQuery() = default;

    /// The highest ground at this latitude and longitude. The height in `position` is ignored.
    virtual SurfaceSample sample(const GeodeticPosition& position) const = 0;

    /// The arresting cable nearest to the end of a hook there, if one is within reach. Asked while a lowered
    /// hook is close to the ground.
    virtual std::optional<ArrestingCable> arresting_cable(const GeodeticPosition& /*position*/) const {
        return std::nullopt;
    }

    /// The catapult nearest to a nose wheel there, if one is within reach. Asked for aircraft with a launch
    /// bar that stand or roll on their wheels.
    virtual std::optional<Catapult> catapult(const GeodeticPosition& /*position*/) const {
        return std::nullopt;
    }
};

} // namespace circuit::simulation
