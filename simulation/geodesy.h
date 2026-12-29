#pragma once

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace circuit::simulation {

/// WGS84. The ellipsoid surface is treated as mean sea level; there is no geoid model.
inline constexpr double kEarthEquatorialRadiusM = 6'378'137.0;
inline constexpr double kEarthFlattening = 1.0 / 298.257'223'563;
inline constexpr double kEarthEccentricitySquared = kEarthFlattening * (2.0 - kEarthFlattening);

struct GeodeticPosition {
    double latitude_rad = 0.0;  ///< North positive.
    double longitude_rad = 0.0; ///< East positive.
    double height_m = 0.0;      ///< Above the ellipsoid.
};

/// ECEF: origin at the Earth's centre, +X through (0, 0), +Y through (0, 90 E), +Z through the north pole.
glm::dvec3 ecef_from_geodetic(const GeodeticPosition& position);

/// Inverse of ecef_from_geodetic. Accurate to well under a millimetre at flight altitudes, poles included.
/// Not meaningful near the Earth's centre.
GeodeticPosition geodetic_from_ecef(const glm::dvec3& ecef_m);

/// A tangent frame fixed to the Earth at an anchor point: +X east, +Y up, -Z north (right-handed).
/// These are also the renderer's axes, so no axis swap exists between simulation and rendering.
class LocalFrame {
public:
    explicit LocalFrame(const GeodeticPosition& anchor);

    glm::dvec3 position_to_local(const glm::dvec3& ecef_m) const;
    glm::dvec3 position_to_ecef(const glm::dvec3& local_m) const;
    glm::dvec3 vector_to_local(const glm::dvec3& ecef) const { return local_from_ecef_ * ecef; }
    glm::dvec3 vector_to_ecef(const glm::dvec3& local) const { return ecef_from_local_ * local; }

    const glm::dquat& local_from_ecef() const { return local_from_ecef_; }
    const glm::dquat& ecef_from_local() const { return ecef_from_local_; }

private:
    glm::dvec3 origin_ecef_m_;
    glm::dquat ecef_from_local_;
    glm::dquat local_from_ecef_;
};

/// Attitude (body to local) for an aircraft with the given true heading, pitch and bank.
/// Heading is clockwise from north, pitch is nose-up positive, bank is right-wing-down positive.
glm::dquat local_from_body(double heading_rad, double pitch_rad, double bank_rad);

} // namespace circuit::simulation
