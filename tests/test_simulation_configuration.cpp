#include "aircraft/aircraft_definition.h"
#include "engine/core/file.h"
#include "simulation/contract_version.h"
#include "simulation/simulation_snapshot.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <string>
#include <variant>

using namespace circuit;
using Catch::Matchers::WithinAbs;

namespace {
std::string profile() {
    auto bytes =
        core::read_file(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft/f16c/aircraft.cfg")
            .value();
    return {bytes.begin(), bytes.end()};
}

void replace_line(std::string& text, const std::string& key, const std::string& line) {
    const auto start = text.find(key + " =");
    REQUIRE(start != std::string::npos);
    text.replace(start, text.find('\n', start) - start, line);
}

void rejects(const std::string& text, const std::string& key) {
    const auto result = aircraft::parse_aircraft_definition(text, "test.cfg");
    REQUIRE_FALSE(result);
    CHECK_THAT(result.error().message, Catch::Matchers::ContainsSubstring(key));
}
} // namespace

TEST_CASE("Flight configuration converts source units at load time", "[simulation][configuration]") {
    CHECK(simulation::kContractVersion == 9);
    const auto config = aircraft::parse_aircraft_definition(profile(), "test.cfg").value().configuration;
    CHECK(config.aero.area_m2 == 27.87);
    CHECK(config.gear.braking_m_s2 == 5.0);
    CHECK(config.response.max_g == 9.0);
    REQUIRE(config.flaps.settings.size() == 1);
    CHECK(config.flaps.automatic);
    // Round trips use a few double precision rounding units at this scale.
    CHECK_THAT(config.flaps.gear_angle_rad * config.flaps.cl_per_rad, WithinAbs(0.25, 1e-15));
    const auto& jet = std::get<simulation::JetParameters>(config.engine);
    CHECK(jet.wet_thrust_n == 131000.0);
    CHECK_THAT(jet.dry_tsfc_kg_per_n_s * 3600.0, WithinAbs(0.0775, 1e-15));
}

TEST_CASE("Flight configuration names malformed and unexpected keys", "[simulation][configuration]") {
    for (const auto* value : {"", "aero.area_m2 = nan", "aero.area_m2 = inf", "aero.area_m2 = 0"}) {
        auto text = profile();
        replace_line(text, "aero.area_m2", value);
        rejects(text, "aero.area_m2");
    }
    rejects(profile() + "\npiston.power_w = 134000\n", "piston.power_w");
    for (const auto* value : {"0", "1.5", "1e100"}) {
        auto text = profile();
        replace_line(text, "flaps.count", std::string("flaps.count = ") + value);
        rejects(text, "flaps.count");
    }
    auto text = profile();
    replace_line(text, "flaps.takeoff_setting", "flaps.takeoff_setting = 1");
    rejects(text, "flaps.takeoff_setting");
}

TEST_CASE("Dry jets require both wet quantities to be zero", "[simulation][configuration]") {
    auto text = profile();
    replace_line(text, "jet.wet_thrust_n", "jet.wet_thrust_n = 0");
    rejects(text, "jet.wet_tsfc_kg_per_n_h");
    replace_line(text, "jet.wet_tsfc_kg_per_n_h", "jet.wet_tsfc_kg_per_n_h = 0");
    REQUIRE(aircraft::parse_aircraft_definition(text, "test.cfg"));
}

TEST_CASE("Piston configuration and indexed flap settings load independently of jet fields",
          "[simulation][configuration]") {
    auto text = profile();
    text.replace(text.find("engine.kind"), text.find("model.file") - text.find("engine.kind"),
                 R"(engine.kind = piston
piston.power_w = 134000
piston.static_thrust_n = 1700
piston.efficiency = 0.62
piston.bsfc_kg_per_kwh = 0.27
piston.stability_per_s = 3
piston.trim_m_s = 51.44
)");
    replace_line(text, "flaps.count", "flaps.count = 2\nflaps.1.angle_deg = 10\nflaps.1.limit_m_s = 55");
    const auto config = aircraft::parse_aircraft_definition(text, "test.cfg").value().configuration;
    const auto& piston = std::get<simulation::PistonParameters>(config.engine);
    // One kWh is 3.6 MJ. Allow rounding in division and multiplication.
    CHECK_THAT(piston.bsfc_kg_per_j * 3600000.0, WithinAbs(0.27, 1e-15));
    REQUIRE(config.flaps.settings.size() == 2);
    CHECK(config.flaps.settings[1].angle_rad == glm::radians(10.0));
    replace_line(text, "flaps.1.angle_deg", "flaps.1.angle_deg = 0");
    rejects(text, "flaps.1.angle_deg");
}

TEST_CASE("Snapshots interpolate flight data across the angle of attack branch cut",
          "[simulation][snapshot]") {
    simulation::SimulationSnapshot snapshot;
    snapshot.previous.angle_of_attack_rad = glm::radians(179.0);
    snapshot.current.angle_of_attack_rad = glm::radians(-179.0);
    snapshot.current.sideslip_rad = 0.2;
    snapshot.current.load_factor = 3.0;
    snapshot.current.leading_edge_flap_rad = 0.4;
    snapshot.current.trailing_edge_flap_rad = 0.6;
    const auto mid = simulation::interpolated(snapshot, 0.5);
    CHECK_THAT(std::abs(mid.angle_of_attack_rad),
               WithinAbs(std::numbers::pi, 1e-14)); // Conversion and wrapping roundoff.
    CHECK(mid.sideslip_rad == 0.1);
    CHECK(mid.load_factor == 1.5);
    CHECK(mid.leading_edge_flap_rad == 0.2);
    CHECK(mid.trailing_edge_flap_rad == 0.3);
    CHECK(simulation::interpolated(snapshot, 1).angle_of_attack_rad == snapshot.current.angle_of_attack_rad);
}

TEST_CASE("Ground profiles reject absent, nonphysical or contradictory rig inputs",
          "[simulation][configuration]") {
    auto text = profile();
    replace_line(text, "wheels.track_m", "");
    rejects(text, "wheels.track_m");
    text = profile();
    replace_line(text, "wheels.main_spring_n_m", "wheels.main_spring_n_m = 0");
    rejects(text, "wheels.main_spring_n_m");
    text = profile();
    replace_line(text, "wheels.free_caster", "wheels.free_caster = true");
    rejects(text, "wheels.steer_deg");
}

TEST_CASE("Wheel compression interpolates while loads reflect the latest contact", "[simulation][snapshot]") {
    simulation::SimulationSnapshot s;
    s.current.wheels[2] = {0.1, 1200, 2.5};
    const auto display = simulation::interpolated(s, 0.5);
    CHECK(display.wheels[2].compression_m == 0.05);
    CHECK(display.wheels[2].normal_n == 1200);
    CHECK(display.wheels[2].slip_m_s == 2.5);
    CHECK(display.wheels[0].normal_n == 0);
}
