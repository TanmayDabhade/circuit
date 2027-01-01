#include "aircraft/aircraft_definition.h"
#include "aircraft/stores.h"
#include "engine/input/input_state.h"
#include "game/command_line.h"
#include "game/control_source.h"
#include "game/flight.h"
#include "game/flight_start.h"
#include "game/store_meshes.h"
#include "halden.h"
#include "world/airfield.h"

#include <algorithm>
#include <array>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

using namespace circuit;
using aircraft::Loadout;
using aircraft::Station;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;

namespace {

simulation::AircraftConfiguration f16() {
    return aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                 "assets/aircraft/f16c/aircraft.cfg")
        .value();
}

Loadout loadout(std::string_view text) {
    return aircraft::loadout_from_text(text).value();
}

const world::FlatAirfieldSurface& airfield() {
    static const world::FlatAirfieldSurface surface({0.0, -2.6, 0.0}, world::RunwayDefinition{});
    return surface;
}

struct Run {
    double speed_after_5_s = 0.0;
    double lift_off_s = 0.0;
};
/// Full afterburner down the runway, and back stick from 80 m/s.
Run take_off(const simulation::AircraftConfiguration& aircraft) {
    const auto start =
        game::flight_start(game::StartPlace::kRunway, aircraft, halden(), airfield().frame(), airfield())
            .value();
    auto flight = game::Flight::create(aircraft, start, airfield().frame()).value();
    simulation::AircraftControls controls;
    controls.throttle = 1.0;
    Run run;
    for (int step = 1; step <= 60 * 45; ++step) {
        const auto& state = flight.simulation().state();
        const double speed = glm::length(state.velocity_ecef_m_s);
        controls.pitch = speed > 80.0 && state.angle_of_attack_rad < glm::radians(11.0) ? 0.5 : 0.0;
        flight.step(controls, airfield());
        REQUIRE_FALSE(flight.crash());
        if (step == 300) {
            run.speed_after_5_s = glm::length(flight.simulation().state().velocity_ecef_m_s);
        }
        if (!flight.simulation().state().on_ground) {
            run.lift_off_s = step / 60.0;
            break;
        }
    }
    REQUIRE(run.lift_off_s > 0.0); // Otherwise it never left the runway.
    return run;
}

} // namespace

TEST_CASE("Every preset may take off, and its text reads back", "[stores]") {
    for (const auto& preset : aircraft::loadout_presets()) {
        CAPTURE(preset.id);
        CHECK(loadout(preset.id) == preset.loadout);
        CHECK(loadout(aircraft::text_of(preset.loadout)) == preset.loadout);
        CHECK(std::ranges::none_of(aircraft::remarks(f16(), preset.loadout),
                                   [](const auto& remark) { return remark.forbidden; }));
        CHECK_THAT(preset.loadout.left_heavy_n_m(),
                   WithinAbs(0.0, preset.loadout.at(Station::k5R).type != nullptr ? 2000.0 : 1e-6));
    }
}

TEST_CASE("Eight Sidewinders and two tanks", "[stores]") {
    const Loadout chosen = loadout("dogfight");
    CHECK(chosen.count("AIM-9X") == 8);
    CHECK(chosen.count("TANK 370") == 2);
    // 186 lb each, two empty tanks of 185 kg, two twin rails of 60 kg.
    CHECK_THAT(chosen.mass_kg(), WithinAbs(8 * 186 * 0.45359237 + 2 * 185 + 2 * 60, 0.01));
    CHECK_THAT(chosen.fuel_kg(), WithinAbs(740 * 6.7 * 0.45359237, 0.01));
    const auto remarks = aircraft::remarks(f16(), chosen);
    REQUIRE(remarks.size() == 1);
    CHECK_THAT(remarks[0].text, ContainsSubstring("NOT FIELDED"));
}

TEST_CASE("Stations take only what fits them", "[stores]") {
    CHECK_THAT(aircraft::loadout_from_text("1=GBU-12").error().message,
               ContainsSubstring("Station 1 cannot carry"));
    CHECK_FALSE(aircraft::loadout_from_text("10=AIM-9X"));
    CHECK_FALSE(aircraft::loadout_from_text("1=AIM-54"));
    CHECK_FALSE(aircraft::loadout_from_text("nonsense"));
    Loadout chosen;
    for (std::size_t i = 0; i < aircraft::kStationCount; ++i) {
        const auto station = static_cast<Station>(i);
        CAPTURE(chosen.name_of(station));
        const Loadout before = chosen;
        int choices = 0;
        do {
            chosen.cycle(station, 1);
            ++choices;
            CHECK(loadout(aircraft::text_of(chosen)) == chosen);
        } while (chosen != before && choices < 100);
        CHECK(choices >= 2);
        CHECK(choices < 100);
        chosen.cycle(station, 1);
        chosen.cycle(station, -1);
        CHECK(chosen == before);
    }
}

TEST_CASE("The ground crew speaks up", "[stores]") {
    const auto texts = [](std::string_view text) {
        std::string all;
        for (const auto& remark : aircraft::remarks(f16(), loadout(text))) {
            all += remark.text + (remark.forbidden ? "! " : " ");
        }
        return all;
    };
    CHECK(texts("clean").empty());
    CHECK_THAT(texts("3=GBU-12,7=GBU-12"), ContainsSubstring("WITHOUT A TARGETING POD"));
    CHECK(texts("3=GBU-12,7=GBU-12,5R=SNIPER").empty());
    CHECK(texts("3=GBU-38,7=GBU-38").empty()); // Satellites guide those.
    CHECK_THAT(texts("3=GBU-31"), ContainsSubstring("LEFT WING HEAVY"));
    CHECK_THAT(texts("7=GBU-31"), ContainsSubstring("RIGHT WING HEAVY"));
    CHECK_THAT(texts("1=AIM-120C,2=AIM-120C,3=GBU-24,4=GBU-24,5=TANK300,6=GBU-24,7=GBU-24,8=AIM-120C,"
                     "9=AIM-120C,CFT=CFT"),
               ContainsSubstring("OVER MAX TAKEOFF WEIGHT") && ContainsSubstring("!"));
}

TEST_CASE("Stores change how the aircraft flies", "[stores]") {
    const auto clean = f16();
    const auto strike = aircraft::with_loadout(clean, loadout("lgb"));
    CHECK_THAT(strike.payload_mass_kg + strike.fuel_capacity_kg + strike.empty_mass_kg,
               WithinAbs(aircraft::takeoff_mass_kg(clean, loadout("lgb")), 1e-6));
    CHECK(strike.aero.cd_zero > 1.2 * clean.aero.cd_zero);
    CHECK(strike.response.alpha_limit_rad < clean.response.alpha_limit_rad);
    CHECK(strike.response.roll_rad_s < clean.response.roll_rad_s);
    // Missiles alone leave the limits of the flight controls as they are.
    const auto fighter = aircraft::with_loadout(clean, loadout("dca"));
    CHECK(fighter.response.alpha_limit_rad == clean.response.alpha_limit_rad);
    CHECK(fighter.aero.cd_zero > clean.aero.cd_zero);

    const Run light = take_off(clean);
    const Run heavy = take_off(strike);
    CHECK(heavy.speed_after_5_s < 0.85 * light.speed_after_5_s);
    CHECK(heavy.lift_off_s > light.lift_off_s + 1.0);
}

TEST_CASE("Every preset can leave the runway and start in the air", "[stores]") {
    for (const auto& preset : aircraft::loadout_presets()) {
        CAPTURE(preset.id);
        const auto aircraft = aircraft::with_loadout(f16(), preset.loadout);
        CHECK(take_off(aircraft).lift_off_s < 40.0);
        CHECK(game::flight_start(game::StartPlace::kAir, aircraft, halden(), airfield().frame(), airfield()));
    }
}

TEST_CASE("Every store has a shape that hangs clear of the ground", "[stores]") {
    CHECK(game::store_mesh({}).indices.empty());
    for (const aircraft::StoreFit& fit : aircraft::carriage_of("f16c").fits) {
        for (std::size_t i = 0; i < aircraft::kStationCount && fit.type != nullptr; ++i) {
            Loadout one;
            one.set(static_cast<Station>(i), fit);
            if (one == Loadout{}) {
                continue;
            }
            CAPTURE(fit.code, i);
            const core::MeshData mesh = game::store_mesh(one);
            REQUIRE_FALSE(mesh.indices.empty());
            const auto [low, high] = std::ranges::minmax(mesh.positions, {}, &glm::vec3::y);
            // The wheels stand 1.6 m below the origin.
            CHECK(low.y > -1.6F + 0.15F);
            CHECK(high.y < 1.2F);
            const bool finite = std::ranges::all_of(mesh.positions, [](const glm::vec3& p) {
                return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
            });
            CHECK(finite);
            // A 370 gal tank reaches from the inlet to the end of the wing, no store farther.
            CHECK(std::ranges::max(mesh.positions, {}, &glm::vec3::z).z < 5.6F);
            CHECK(std::ranges::min(mesh.positions, {}, &glm::vec3::z).z > -4.0F);
        }
    }
}

TEST_CASE("A left store and the same one on the right are mirror images", "[stores]") {
    const auto extent = [](std::string_view text) {
        const core::MeshData mesh = game::store_mesh(loadout(text));
        const auto [low, high] = std::ranges::minmax(mesh.positions, {}, &glm::vec3::x);
        return std::array{low.x, high.x};
    };
    for (const auto& [left, right] :
         std::array<std::array<std::string_view, 2>, 4>{{{"1=AIM-9X", "9=AIM-9X"},
                                                         {"3=2xGBU-12", "7=2xGBU-12"},
                                                         {"4=TANK370", "6=TANK370"},
                                                         {"2=AIM-120C", "8=AIM-120C"}}}) {
        CAPTURE(left);
        CHECK_THAT(extent(left)[0], WithinAbs(-extent(right)[1], 0.005));
        CHECK_THAT(extent(left)[1], WithinAbs(-extent(right)[0], 0.005));
    }
}

TEST_CASE("The command line and recordings know the stores", "[stores][game]") {
    const auto parse = [](std::string_view text) {
        const std::array<std::string_view, 2> arguments{"--loadout", text};
        return game::parse_command_line(arguments);
    };
    CHECK(parse("lgb").value().loadout == loadout("lgb"));
    CHECK(parse("lgb").value().skip_menu);
    CHECK_THAT(parse("5=GBU-12").error().message, ContainsSubstring("Station 5 cannot carry GBU-12"));
    // The stores are those of the aircraft, whichever is named first.
    const std::array<std::string_view, 4> raptor{"--loadout", "sdb", "--aircraft", "f22a"};
    CHECK(game::parse_command_line(raptor).value().loadout.count("GBU-39") == 8);
    CHECK(game::parse_command_line(std::span(raptor).subspan(2)).value().loadout.count("AIM-120C") == 6);
    const std::array<std::string_view, 4> wrong{"--aircraft", "f22a", "--loadout", "lgb"};
    CHECK_FALSE(game::parse_command_line(wrong));

    const auto file = std::filesystem::temp_directory_path() / "circuit_test_stores.txt";
    game::CommandLine options;
    options.loadout = loadout("lgb");
    options.record = file;
    auto pilot = game::ControlSource::create(options, "f16c", "abc", 1, {}).value();
    pilot.next(input::InputState{});
    REQUIRE(pilot.finish());
    options.record.reset();
    options.replay = file;
    const auto accepted = game::ControlSource::create(options, "f16c", "abc", 1, {});
    CHECK((accepted ? "" : accepted.error().message) == "");
    options.loadout = loadout("clean");
    const auto refused = game::ControlSource::create(options, "f16c", "abc", 1, {});
    REQUIRE_FALSE(refused);
    CHECK_THAT(refused.error().message, ContainsSubstring("--loadout 1=AIM-120C,2=AIM-9X,3=2xGBU-12"));
    std::filesystem::remove(file);
}
