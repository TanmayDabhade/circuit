#include "aircraft/aircraft_definition.h"
#include "simulation/aerodynamics.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/propulsion.h"
#include "simulation/simulation_clock.h"

#include <catch_amalgamated.hpp>
#include <filesystem>

namespace {
using namespace circuit::simulation;
using Catch::Matchers::WithinAbs;
TEST_CASE("Military and incremental afterburner thrust and consumption follow P03", "[simulation][engine]") {
    auto c = circuit::aircraft::load_aircraft_definition(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                         "assets/aircraft/f16c/aircraft.cfg")
                 .value()
                 .configuration;
    CHECK(engine_output(c, 0, 1.225, 0).flow_kg_s == 0);
    const auto military = engine_output(c, 0.9, 1.225, 0);
    CHECK(military.thrust_n == 76000);
    // Rounding of normalized thrust fractions and hourly unit conversions.
    CHECK_THAT(military.flow_kg_s, WithinAbs(5890.0 / 3600, 1e-14));
    const auto wet = engine_output(c, 1, 1.225, 0);
    CHECK_THAT(wet.thrust_n, WithinAbs(131000, 1e-9));
    CHECK_THAT(wet.flow_kg_s, WithinAbs(16340.0 / 3600, 1e-14));
    CHECK_THAT(engine_output(c, 0.95, 1.225, 0).thrust_n, WithinAbs(103500, 1e-9));
    CHECK(engine_output(c, 1, 0.5, 0).thrust_n < wet.thrust_n);
    auto& jet = std::get<JetParameters>(c.engine);
    jet.wet_thrust_n = 0;
    jet.wet_tsfc_kg_per_n_s = 0;
    CHECK(engine_output(c, 0.5, 1.225, 0).thrust_n == 38000);
}

TEST_CASE("Propeller thrust has a static cap and a power limited regime", "[simulation][engine]") {
    AircraftConfiguration c;
    c.engine = PistonParameters{134000, 1700, 0.62, 0.27 / 3600000, 3, 51};
    CHECK(engine_output(c, 1, 1.225, 0).thrust_n == 1700);
    const auto fast = engine_output(c, 1, 1.225, 100);
    CHECK_THAT(fast.thrust_n, WithinAbs(830.8, 1e-12));
    CHECK_THAT(fast.flow_kg_s, WithinAbs(36.18 / 3600, 1e-15));
    CHECK(engine_output(c, 1, 0.1, 0).thrust_n == 0);
}

TEST_CASE("Payload and remaining fuel contribute to mass and a partial last tick conserves fuel",
          "[simulation][engine]") {
    AircraftConfiguration c;
    c.empty_mass_kg = 900;
    c.payload_mass_kg = 100;
    AircraftState s;
    s.fuel_kg = 50;
    CHECK(mass_kg(c, s) == 1050);
    c.payload_mass_kg += 250;
    CHECK(mass_kg(c, s) == 1300);
    s.fuel_kg = kStepSeconds / 2;
    CHECK(burn_fuel(s, {500, 1}, kStepSeconds) == 250);
    CHECK(s.fuel_kg == 0);
    CHECK(burn_fuel(s, {500, 1}, kStepSeconds) == 0);
    CHECK(mass_kg(c, s) == 1250);
}
} // namespace

namespace {
struct SeaLevelStrip final : SurfaceQuery {
    SurfaceSample sample(const GeodeticPosition& p) const override {
        return {0, LocalFrame(p).vector_to_ecef({0, 1, 0}), SurfaceKind::kRunway};
    }
};

TEST_CASE("Propeller aircraft meet sea-level roll and excess-power climb targets at gross weight",
          "[simulation][propeller]") {
    for (bool cessna : {true, false}) {
        const std::string id = cessna ? "c172s" : "da40ng";
        CAPTURE(id);
        auto c = circuit::aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                                "assets/aircraft" / id / "aircraft.cfg")
                     .value();
        const double mass = cessna ? 1157 : 1310;
        c.payload_mass_kg = mass - c.empty_mass_kg - c.fuel_capacity_kg;
        const SeaLevelStrip runway;
        const auto start = parked_state(c, {0, 0, 0}, 0, runway);
        AircraftSimulation sim(c, start);
        AircraftControls controls;
        controls.throttle = 1;
        controls.pitch = 1;
        controls.flap_setting = c.flaps.takeoff_setting;
        for (int tick = 0; tick < 3600 && sim.state().on_ground; ++tick)
            sim.step(controls, {}, runway);
        REQUIRE_FALSE(sim.state().on_ground);
        // At longitude and latitude zero the ECEF Z axis points north along the runway.
        const double roll = sim.state().position_ecef_m.z;
        const double target_m = cessna ? 293 : 397;
        const double target_fpm = cessna ? 730 : 651;
        // D11 sea-level acceptance bands from the engineering backlog.
        CHECK_THAT(roll, WithinAbs(target_m, target_m * 0.15));
        const double weight = mass * kStandardGravityM_s2;
        double best_fpm = 0;
        for (double v = 25; v < 90; v += 0.25) {
            const double scale = 0.5 * 1.225 * v * v * c.aero.area_m2;
            const double cl = weight / scale;
            if (cl > c.aero.cl_max)
                continue;
            const double drag = scale * drag_coefficient(c, start, cl, v / 340.294);
            const double available = engine_output(c, 1, 1.225, v).thrust_n;
            best_fpm = std::max(best_fpm, (available - drag) * v / weight * 60 / 0.3048);
        }
        CHECK_THAT(best_fpm, WithinAbs(target_fpm, target_fpm * 0.10));
    }
}
} // namespace
