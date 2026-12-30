#include "simulation/aircraft_simulation.h"
#include "simulation/surface_sweep.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <numbers>

namespace {
using namespace circuit::simulation;

struct Terrain final : SurfaceQuery {
    LocalFrame frame{{0, 0, 0}};
    double slope = 0;
    bool lip = false;
    SurfaceSample sample(const GeodeticPosition& p) const override {
        const auto x = frame.position_to_local(ecef_from_geodetic({p.latitude_rad, p.longitude_rad, 0})).x;
        const bool raised = lip && x >= 2 && x < 4;
        return {raised ? 4.0 : slope * x, frame.vector_to_ecef(glm::normalize(glm::dvec3(-slope, 1, 0))),
                raised ? SurfaceKind::kRunway : SurfaceKind::kTerrain};
    }
};

TEST_CASE("A 300 m/s descent locates the first sloped or flat crossing in every heading",
          "[simulation][contact]") {
    Terrain terrain;
    for (double slope : {-0.25, 0.0, 0.25}) {
        terrain.slope = slope;
        for (int degree = 0; degree < 360; ++degree) {
            const double az = degree * std::numbers::pi / 180;
            const auto start = terrain.frame.position_to_ecef({0, 4, 0});
            const auto end = terrain.frame.position_to_ecef({5 * std::cos(az), -1, 5 * std::sin(az)});
            const auto hit = sweep_surface(terrain, start, end, 1.5);
            REQUIRE(hit);
            // 10 micrometres of bisection plus local tangent plane curvature over seven metres.
            CHECK(std::abs(hit->fraction - 2.5 / (5 + 5 * slope * std::cos(az))) < 1e-5);
        }
    }
}

TEST_CASE("A diagonal track hits a two metre runway lip between clear endpoints", "[simulation][contact]") {
    Terrain terrain;
    terrain.lip = true;
    AircraftConfiguration config;
    config.origin_height_m = 1.5;
    AircraftState state;
    state.position_ecef_m = terrain.frame.position_to_ecef({0, 4, 0});
    state.velocity_ecef_m_s = terrain.frame.vector_to_ecef({360, -30, 90});
    AircraftSimulation sim(config, state);
    sim.step({}, {}, terrain);
    REQUIRE(sim.state().on_ground);
    REQUIRE(sim.events().events().size() == 1);
    CHECK(sim.events().events().front().tick == 1);
    const auto point = terrain.frame.position_to_local(sim.state().position_ecef_m);
    CHECK(std::abs(point.x - 2) < 2e-5);
    CHECK(std::abs(point.z - 0.5) < 2e-5);
    CHECK(std::abs(point.y - 5.5) < 2e-5);
}

TEST_CASE("Swept contact distinguishes separation, initial penetration and a clear overflight",
          "[simulation][contact]") {
    Terrain t;
    const auto at = [&](double x, double y) { return t.frame.position_to_ecef({x, y, 0}); };
    CHECK_FALSE(sweep_surface(t, at(0, 1), at(0, 3), 1));
    const auto inside = sweep_surface(t, at(0, 0), at(0, 3), 1);
    REQUIRE(inside);
    CHECK(inside->fraction == 0);
    t.lip = true;
    CHECK_FALSE(sweep_surface(t, at(0, 6), at(6, 6), 1));
    const auto vertical = sweep_surface(t, at(0, 4), at(0, -1), 1);
    REQUIRE(vertical);
    CHECK(std::abs(vertical->fraction - 0.6) < 3e-6);
}
} // namespace
