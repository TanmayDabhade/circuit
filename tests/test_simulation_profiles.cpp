#include "aircraft/aircraft_definition.h"
#include "simulation/aerodynamics.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/propulsion.h"
#include "simulation/standard_atmosphere.h"
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <string>

namespace {
using namespace circuit::simulation;
struct FlatGround final : SurfaceQuery {
    SurfaceSample sample(const GeodeticPosition& location) const override {
        return {0, LocalFrame(location).vector_to_ecef({0, 1, 0}), SurfaceKind::kRunway};
    }
};

AircraftConfiguration profile(const std::string& id) {
    const auto path = std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft" / id / "aircraft.cfg";
    const auto loaded = circuit::aircraft::load_aircraft_configuration(path);
    REQUIRE(loaded);
    if (id == "c172s" || id == "da40ng")
        CHECK_FALSE(circuit::aircraft::load_aircraft_definition(path));
    return loaded.value();
}

TEST_CASE("All four clean stall speeds agree with the migration table", "[simulation][profiles]") {
    struct Target {
        const char* id;
        double stall_kt;
    };
    // FLIGHT_PERFORMANCE.md at sea level and full fuel, rounded to the nearest 0.1 kt.
    constexpr Target kTargets[] = {{"f16c", 144.4}, {"c172s", 50.3}, {"f18c", 136.4}, {"da40ng", 58.8}};
    for (const auto& target : kTargets) {
        CAPTURE(target.id);
        const auto c = profile(target.id);
        AircraftState s;
        s.fuel_kg = c.fuel_capacity_kg;
        const auto speed =
            std::sqrt(2 * mass_kg(c, s) * 9.81 / (1.225 * c.aero.area_m2 * lift_curve(c, s).peak));
        CHECK_THAT(speed * 1.943844, Catch::Matchers::WithinAbs(target.stall_kt, 0.05));
    }
}

TEST_CASE("At fixed throttle the same impulse accelerates a heavier load less", "[simulation][profiles]") {
    auto c = profile("f16c");
    const LocalFrame frame({0, 0, 2000});
    AircraftState s;
    s.position_ecef_m = frame.position_to_ecef({0, 0, 0});
    s.ecef_from_body = frame.ecef_from_local();
    s.fuel_kg = 1000;
    AircraftControls u;
    u.throttle = 1;
    const auto thrust_impulse = [&]() {
        AircraftSimulation sim(c, s);
        sim.step(u, {}, FlatGround{});
        const double delta = -frame.vector_to_local(sim.state().velocity_ecef_m_s).z;
        CHECK(sim.state().fuel_kg < s.fuel_kg);
        // Zero airspeed gives zero aerodynamic loads. Allow double precision frame rotation error.
        CHECK_THAT(delta * mass_kg(c, sim.state()), Catch::Matchers::WithinAbs(131000 * kStepSeconds, 1e-9));
        return delta;
    };
    const double light = thrust_impulse();
    c.payload_mass_kg += 2000;
    CHECK(thrust_impulse() < light);
}

TEST_CASE("Unpowered flight dissipates energy over a minute", "[simulation][energy]") {
    const auto c = profile("f16c");
    const LocalFrame frame({0, 0, 12000});
    AircraftState s;
    s.position_ecef_m = frame.position_to_ecef({0, 0, 0});
    s.ecef_from_body = frame.ecef_from_local();
    s.velocity_ecef_m_s = frame.vector_to_ecef({0, 0, -230});
    s.gear_extension = 0;
    const auto energy = [](const AircraftState& a) {
        return 0.5 * glm::dot(a.velocity_ecef_m_s, a.velocity_ecef_m_s) +
               kStandardGravityM_s2 * geodetic_from_ecef(a.position_ecef_m).height_m;
    };
    AircraftSimulation sim(c, s);
    AircraftControls u;
    u.gear_down = false;
    u.throttle = 1; // Empty tank.
    const auto start = energy(s);
    for (int i = 0; i < 3600; ++i) {
        sim.step(u, standard_atmosphere(geodetic_from_ecef(sim.state().position_ecef_m).height_m),
                 FlatGround{});
        REQUIRE(energy(sim.state()) <= start * 1.001); // Level 3 one-minute bound.
    }
    CHECK_FALSE(sim.state().on_ground);
    CHECK(energy(sim.state()) < start);
}

TEST_CASE("A ten second zero lift coast converges at first order", "[simulation][convergence]") {
    auto c = profile("c172s");
    c.aero.cl_zero = 0;
    const double total_kg = 1000;
    const auto coast = [&](int hz) {
        AircraftState s;
        s.velocity_ecef_m_s = {0, 0, -50};
        for (int i = 0; i < 10 * hz; ++i) {
            const auto loads = air_loads(c, s, {}, total_kg, kStandardGravityM_s2);
            s.velocity_ecef_m_s += loads.acceleration_m_s2 / static_cast<double>(hz);
            s.position_ecef_m += s.velocity_ecef_m_s / static_cast<double>(hz);
        }
        return -s.position_ecef_m.z;
    };
    // Axial drag alone gives dv/dt = -k v^2 and x = log(1 + k v0 t) / k.
    const double k = 0.5 * 1.225 * c.aero.area_m2 * c.aero.cd_zero / total_kg;
    const double exact = std::log1p(k * 50 * 10) / k;
    const double coarse = coast(60);
    const double fine = coast(120);
    CAPTURE(exact, coarse, fine);
    // k v0 dt < 0.00025, so a 1% margin covers higher-order terms in the error ratio.
    CHECK_THAT((exact - fine) / (exact - coarse), Catch::Matchers::WithinAbs(0.5, 0.005));
}
} // namespace
