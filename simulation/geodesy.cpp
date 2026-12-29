#include "simulation/geodesy.h"

#include <cmath>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>

namespace circuit::simulation {
namespace {

/// Distance from the surface to the polar axis along the ellipsoid normal.
double prime_vertical_radius_m(double sin_latitude) {
    return kEarthEquatorialRadiusM / std::sqrt(1.0 - kEarthEccentricitySquared * sin_latitude * sin_latitude);
}

glm::dquat ecef_from_local_rotation(const GeodeticPosition& anchor) {
    const double sin_lat = std::sin(anchor.latitude_rad);
    const double cos_lat = std::cos(anchor.latitude_rad);
    const double sin_lon = std::sin(anchor.longitude_rad);
    const double cos_lon = std::cos(anchor.longitude_rad);
    const glm::dvec3 east(-sin_lon, cos_lon, 0.0);
    const glm::dvec3 up(cos_lat * cos_lon, cos_lat * sin_lon, sin_lat);
    const glm::dvec3 south(sin_lat * cos_lon, sin_lat * sin_lon, -cos_lat);
    return glm::normalize(glm::quat_cast(glm::dmat3(east, up, south)));
}

} // namespace

glm::dvec3 ecef_from_geodetic(const GeodeticPosition& position) {
    const double sin_lat = std::sin(position.latitude_rad);
    const double cos_lat = std::cos(position.latitude_rad);
    const double n = prime_vertical_radius_m(sin_lat);
    return {(n + position.height_m) * cos_lat * std::cos(position.longitude_rad),
            (n + position.height_m) * cos_lat * std::sin(position.longitude_rad),
            (n * (1.0 - kEarthEccentricitySquared) + position.height_m) * sin_lat};
}

GeodeticPosition geodetic_from_ecef(const glm::dvec3& ecef_m) {
    // Fixed-point iteration on latitude. The count is constant, so the result is the same on every run and
    // the cost is known; each pass shrinks the error by roughly the eccentricity squared (1/150).
    constexpr int kIterations = 6;
    const double axis_distance = std::hypot(ecef_m.x, ecef_m.y);
    double latitude = std::atan2(ecef_m.z, axis_distance * (1.0 - kEarthEccentricitySquared));
    for (int i = 0; i < kIterations; ++i) {
        const double sin_lat = std::sin(latitude);
        const double n = prime_vertical_radius_m(sin_lat);
        latitude = std::atan2(ecef_m.z + kEarthEccentricitySquared * n * sin_lat, axis_distance);
    }
    // Project onto the normal rather than dividing by cos(latitude), which fails at the poles.
    const double sin_lat = std::sin(latitude);
    const double n = prime_vertical_radius_m(sin_lat);
    const double height = axis_distance * std::cos(latitude) +
                          (ecef_m.z + kEarthEccentricitySquared * n * sin_lat) * sin_lat - n;
    return {latitude, std::atan2(ecef_m.y, ecef_m.x), height};
}

LocalFrame::LocalFrame(const GeodeticPosition& anchor)
    : origin_ecef_m_(ecef_from_geodetic(anchor)), ecef_from_local_(ecef_from_local_rotation(anchor)),
      local_from_ecef_(glm::conjugate(ecef_from_local_)) {}

glm::dvec3 LocalFrame::position_to_local(const glm::dvec3& ecef_m) const {
    // Subtract first: both operands are millions of metres, and rotating them separately loses precision.
    return local_from_ecef_ * (ecef_m - origin_ecef_m_);
}

glm::dvec3 LocalFrame::position_to_ecef(const glm::dvec3& local_m) const {
    return origin_ecef_m_ + ecef_from_local_ * local_m;
}

glm::dquat local_from_body(double heading_rad, double pitch_rad, double bank_rad) {
    // Heading is clockwise seen from above and bank is clockwise seen from behind; both are negative
    // rotations about +Y (up) and +Z (aft).
    return glm::angleAxis(-heading_rad, glm::dvec3(0.0, 1.0, 0.0)) *
           glm::angleAxis(pitch_rad, glm::dvec3(1.0, 0.0, 0.0)) *
           glm::angleAxis(-bank_rad, glm::dvec3(0.0, 0.0, 1.0));
}

} // namespace circuit::simulation
