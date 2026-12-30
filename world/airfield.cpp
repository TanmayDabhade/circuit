#include "world/airfield.h"

#include "world/plan_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <utility>

namespace circuit::world {
namespace {

using core::MeshData;

/// Paints one end of the runway. Works in "approach" coordinates: `across` to the pilot's right of the
/// centreline, `along` from the threshold in the landing direction.
class EndPainter {
public:
    EndPainter(MeshData& mesh, const RunwayDefinition& runway, bool landing_north)
        : mesh_(mesh), half_length_m_(runway.length_m / 2.0), sign_(landing_north ? 1.0 : -1.0) {}

    void rectangle(double across0, double across1, double along0, double along1) {
        const double xa = sign_ * across0;
        const double xb = sign_ * across1;
        const double za = sign_ * (half_length_m_ - along0);
        const double zb = sign_ * (half_length_m_ - along1);
        add_rectangle(mesh_, {std::min(xa, xb), std::min(za, zb)}, {std::max(xa, xb), std::max(za, zb)},
                      kMarkingLayerM);
    }

    void mirrored(double across0, double across1, double along0, double along1) {
        rectangle(across0, across1, along0, along1);
        rectangle(-across1, -across0, along0, along1);
    }

    /// A 3 m by 9 m digit with 0.9 m strokes, its lower left corner at (across, along).
    void digit(int value, double across, double along) {
        constexpr double kW = 3.0;
        constexpr double kH = 9.0;
        constexpr double kT = 0.9;
        const double middle = (kH - kT) / 2.0;
        const auto stroke = [&](double x0, double x1, double y0, double y1) {
            rectangle(across + x0, across + x1, along + y0, along + y1);
        };
        if (value == 1) {
            stroke((kW - kT) / 2.0, (kW + kT) / 2.0, 0.0, kH);
            return;
        }
        // Seven segments; the vertical ones stop short of the horizontal ones so nothing overlaps.
        struct Segments {
            bool top, middle, bottom, upper_left, upper_right, lower_left, lower_right;
        };
        constexpr std::array<Segments, 10> kDigits{{
            {true, false, true, true, true, true, true},    // 0
            {},                                             // 1, above
            {true, true, true, false, true, true, false},   // 2
            {true, true, true, false, true, false, true},   // 3
            {false, true, false, true, true, false, true},  // 4
            {true, true, true, true, false, false, true},   // 5
            {true, true, true, true, false, true, true},    // 6
            {true, false, false, false, true, false, true}, // 7
            {true, true, true, true, true, true, true},     // 8
            {true, true, true, true, true, false, true},    // 9
        }};
        const Segments& on = kDigits.at(static_cast<std::size_t>(value));
        if (on.bottom) {
            stroke(0.0, kW, 0.0, kT);
        }
        if (on.middle) {
            stroke(0.0, kW, middle, middle + kT);
        }
        if (on.top) {
            stroke(0.0, kW, kH - kT, kH);
        }
        if (on.lower_left) {
            stroke(0.0, kT, kT, middle);
        }
        if (on.lower_right) {
            stroke(kW - kT, kW, kT, middle);
        }
        if (on.upper_left) {
            stroke(0.0, kT, middle + kT, kH - kT);
        }
        if (on.upper_right) {
            stroke(kW - kT, kW, middle + kT, kH - kT);
        }
    }

private:
    MeshData& mesh_;
    double half_length_m_;
    double sign_;
};

void paint_end(MeshData& mesh, const RunwayDefinition& runway, bool landing_north) {
    EndPainter paint(mesh, runway, landing_north);

    // Threshold: 1.8 m stripes with 1.8 m gaps, a double gap at the centreline, 30 m long starting 6 m in.
    constexpr double kStripe = 1.8;
    const double edge = runway.width_m / 2.0 - 3.0;
    const int stripes = static_cast<int>(edge / (2.0 * kStripe)); // On each side.
    for (int stripe = 0; stripe < stripes; ++stripe) {
        const double across = kStripe * (1 + 2 * stripe);
        paint.mirrored(across, across + kStripe, 6.0, 36.0);
    }

    // Designator, 12 m beyond the threshold stripes.
    const int opposite = runway.designator > 18 ? runway.designator - 18 : runway.designator + 18;
    const int number = landing_north ? runway.designator : opposite;
    paint.digit(number / 10, -3.75, 48.0);
    paint.digit(number % 10, 0.75, 48.0);

    // Touchdown zone pairs every 150 m and the wider aiming point at 400 m, 18 m apart on the inside. A
    // narrow runway has room for the aiming point only, closer together; a short one, not that far in.
    if (runway.width_m < 45.0) {
        const double along = runway.length_m >= 1500.0 ? 300.0 : 250.0;
        paint.mirrored(4.5, 10.5, along, along + 30.0);
        return;
    }
    for (const double along : {150.0, 300.0, 600.0, 750.0}) {
        const int bars = along < 400.0 ? 3 : 2;
        for (int bar = 0; bar < bars; ++bar) {
            const double across = 9.0 + 3.3 * bar;
            paint.mirrored(across, across + 1.8, along, along + 22.5);
        }
    }
    paint.mirrored(9.0, 17.0, 400.0, 450.0);
}

} // namespace

AirfieldMeshes build_airfield(const RunwayDefinition& runway) {
    AirfieldMeshes meshes;
    const double half_length = runway.length_m / 2.0;
    const double half_width = runway.width_m / 2.0;
    const double paved_half_width = half_width + runway.shoulder_width_m;
    // The material knows a runway of 3,000 by 45 m. UVs measure from its edges, so that the shoulders and the
    // tyre marks of other sizes are in the right places too.
    const glm::dvec2 spare(22.5 - half_width, 1500.0 - half_length);
    for (const double x : {-1.0, 1.0}) {
        for (const double z : {-1.0, 1.0}) {
            const glm::dvec2 side(x, z);
            const glm::dvec2 corner = side * glm::dvec2(paved_half_width, half_length);
            add_rectangle(meshes.pavement, glm::min(corner, 0.0), glm::max(corner, 0.0), 0.0, side * spare);
        }
    }

    paint_end(meshes.markings, runway, true);
    paint_end(meshes.markings, runway, false);

    // Centreline: 30 m stripes, 20 m gaps, between the two designators.
    constexpr double kStripe = 30.0;
    constexpr double kPeriod = 50.0;
    const double limit = half_length - 69.0;
    const int stripes = static_cast<int>(std::floor((2.0 * limit + (kPeriod - kStripe)) / kPeriod));
    const double start = -(stripes * kPeriod - (kPeriod - kStripe)) / 2.0;
    for (int i = 0; i < stripes; ++i) {
        const double z = start + i * kPeriod;
        add_rectangle(meshes.markings, {-0.45, z}, {0.45, z + kStripe}, kMarkingLayerM);
    }
    // Side stripes, 0.9 m wide, just inside the runway edges.
    for (const double x : {-half_width, half_width - 0.9}) {
        add_rectangle(meshes.markings, {x, -half_length}, {x + 0.9, half_length}, kMarkingLayerM);
    }
    return meshes;
}

FlatAirfieldSurface::FlatAirfieldSurface(const simulation::GeodeticPosition& centre,
                                         const RunwayDefinition& runway, AirportLayout layout)
    : frame_(centre), runway_(runway), layout_(std::move(layout)) {}

simulation::SurfaceSample FlatAirfieldSurface::sample(const simulation::GeodeticPosition& position) const {
    // Follow the vertical through `position` to where it crosses the plane y = 0.
    simulation::GeodeticPosition foot = position;
    foot.height_m = 0.0;
    const glm::dvec3 on_ellipsoid = frame_.position_to_local(simulation::ecef_from_geodetic(foot));
    const glm::dvec3 up =
        frame_.vector_to_local(simulation::LocalFrame(foot).vector_to_ecef({0.0, 1.0, 0.0}));

    simulation::SurfaceSample result;
    result.height_m = -on_ellipsoid.y / up.y;
    result.normal_ecef = frame_.vector_to_ecef({0.0, 1.0, 0.0});
    const glm::dvec3 on_plane = on_ellipsoid + up * result.height_m;
    const bool on_runway =
        std::abs(on_plane.x) <= runway_.width_m / 2.0 && std::abs(on_plane.z) <= runway_.length_m / 2.0;
    result.kind =
        on_runway ? simulation::SurfaceKind::kRunway : layout_.surface_at({on_plane.x, -on_plane.z});
    return result;
}

} // namespace circuit::world
