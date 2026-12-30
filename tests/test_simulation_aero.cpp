#include "aircraft/aircraft_definition.h"
#include "simulation/aerodynamics.h"
#include "simulation/simulation_clock.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>

namespace {
using namespace circuit::simulation;
using Catch::Matchers::WithinAbs;

AircraftConfiguration fighter() {
    return circuit::aircraft::load_aircraft_definition(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                       "assets/aircraft/f16c/aircraft.cfg")
        .value()
        .configuration;
}

TEST_CASE("F-16C clean stall, best glide and wave drag follow the migration polar", "[simulation][aero]") {
    const auto c = fighter();
    AircraftState s;
    s.gear_extension = 0;
    const auto curve = lift_curve(c, s);
    // FLIGHT_PERFORMANCE.md, nearest tenth knot or tenth of L/D.
    const double weight_n = 12000 * 9.81;
    const auto knots = [&](double cl) {
        return std::sqrt(2 * weight_n / (1.225 * c.aero.area_m2 * cl)) * 1.943844;
    };
    CHECK_THAT(knots(curve.peak), WithinAbs(144.4, 0.05));
    const double best = std::sqrt(c.aero.cd_zero * std::numbers::pi * c.aero.oswald * c.aero.aspect_ratio);
    CHECK_THAT(best / drag_coefficient(c, s, best, 0.4), WithinAbs(10.7, 0.05));
    // The reference samples a discrete speed grid.
    CHECK_THAT(knots(best), WithinAbs(263.5, 0.5));
    CHECK(lift_coefficient(c.aero, curve, curve.stall_rad + 0.1) < curve.peak);
    CHECK(lift_coefficient(c.aero, curve, -1) < 0);
    // Double precision rounding in the piecewise wave polynomial.
    CHECK_THAT(drag_coefficient(c, s, 0, 0.85), WithinAbs(0.0175, 1e-15));
    CHECK_THAT(drag_coefficient(c, s, 0, 1.1), WithinAbs(0.0495, 1e-15));
    CHECK_THAT(drag_coefficient(c, s, 0, 1.6), WithinAbs(0.0415, 1e-15));
}

TEST_CASE("Lift does no work in wind or vertical flow and drag dissipates energy", "[simulation][aero]") {
    const auto c = fighter();
    EnvironmentState air;
    air.wind_ecef_m_s = {23, 7, 1};
    for (int i = -180; i <= 180; ++i) {
        const double angle = glm::radians(static_cast<double>(i));
        AircraftState s;
        s.velocity_ecef_m_s =
            air.wind_ecef_m_s + glm::dvec3(0, 100 * std::sin(angle), -100 * std::cos(angle));
        const auto loads = air_loads(c, s, air, 12000, 9.81);
        const auto flow = s.velocity_ecef_m_s - air.wind_ecef_m_s;
        // A few ulps of the 100 m/s flow after normalization and dot product.
        CHECK(std::abs(glm::dot(flow, loads.lift_direction)) < 1e-12);
        CHECK(glm::dot(flow, loads.acceleration_m_s2) < 0);
    }
    AircraftState s;
    s.velocity_ecef_m_s = air.wind_ecef_m_s;
    CHECK(air_loads(c, s, air, 12000, 9.81).acceleration_m_s2 == glm::dvec3(0));
    s.velocity_ecef_m_s.x += 20;
    CHECK(air_loads(c, s, air, 12000, 9.81).acceleration_m_s2.x < 0);
}

TEST_CASE("Automatic and manual flap rates respect stops and setting bounds", "[simulation][aero]") {
    auto c = fighter();
    AircraftState s;
    move_flaps(c, s, 100, 0, kStepSeconds);
    CHECK_THAT(s.trailing_edge_flap_rad, WithinAbs(glm::radians(0.25), 1e-15));
    for (int i = 0; i < 120; ++i)
        move_flaps(c, s, 0, 0, kStepSeconds);
    CHECK(s.trailing_edge_flap_rad == glm::radians(20.0));
    CHECK(s.leading_edge_flap_rad == glm::radians(12.0));
    CHECK_THAT(std::sqrt(2 * 12000 * 9.81 / (1.225 * c.aero.area_m2 * lift_curve(c, s).peak)) * 1.943844,
               WithinAbs(125.8, 0.05));
    c.flaps.automatic = false;
    c.flaps.settings.push_back({glm::radians(30.0), 45});
    move_flaps(c, s, 9, 0, 1);
    CHECK_THAT(s.trailing_edge_flap_rad, WithinAbs(glm::radians(26.0), 1e-15));
}
} // namespace
