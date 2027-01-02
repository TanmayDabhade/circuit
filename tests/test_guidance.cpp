#include "aircraft/aircraft_definition.h"
#include "game/circuit_guide.h"
#include "game/flight.h"
#include "game/flight_start.h"
#include "game/warnings.h"
#include "halden.h"
#include "world/airfield.h"
#include "world/approach_guidance.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace circuit;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using game::CircuitGuide;
using game::FlightSituation;
using game::Warning;
using Leg = CircuitGuide::Leg;

namespace {

simulation::AircraftConfiguration configuration(const std::string& id) {
    return aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                 "assets/aircraft" / id / "aircraft.cfg")
        .value();
}

const world::FlatAirfieldSurface& airfield() {
    static const world::FlatAirfieldSurface surface({0.0, -2.6, 0.0}, world::RunwayDefinition{});
    return surface;
}

/// An ordinary moment of a flight that warns of nothing.
FlightSituation cruising() {
    FlightSituation now;
    now.has_flown = true;
    now.angle_of_attack_rad = 0.05;
    now.stall_angle_rad = 0.3;
    now.speed_m_s = 100.0;
    now.stall_speed_m_s = 50.0;
    now.equivalent_speed_m_s = 95.0;
    now.never_exceed_m_s = 200.0;
    now.max_g = 4.0;
    now.min_g = -1.5;
    now.height_m = 300.0;
    return now;
}

} // namespace

TEST_CASE("Each warning comes on at its limit", "[game][warnings]") {
    REQUIRE_FALSE(game::warning(cruising()));
    struct Row {
        Warning expected;
        const char* what;
        std::function<void(FlightSituation&, double)> set; ///< Sets the quantity that decides.
        double quiet, loud;
    };
    using S = FlightSituation;
    const double deg = glm::radians(1.0);
    // Conditions of docs/reference/GAMEPLAY.md, just inside and just outside.
    const std::vector<Row> rows = {
        {Warning::kStall, "angle", [](S& s, double v) { s.angle_of_attack_rad = v; }, 0.275, 0.277},
        {Warning::kStall, "speed", [](S& s, double v) { s.speed_m_s = v; }, 52.6, 52.4},
        {Warning::kPullUp, "rise",
         [](S& s, double v) {
             s.height_m = 80.0;
             s.ground_rise_m = v;
         },
         24.9, 25.1},
        {Warning::kPullUp, "margin",
         [](S& s, double v) {
             s.height_m = v;
             s.ground_rise_m = 200.0;
         },
         260.1, 259.9},
        {Warning::kRoll, "bank",
         [](S& s, double v) {
             s.height_m = 59.0;
             s.bank_rad = v;
         },
         99.0 * deg, 101.0 * deg},
        {Warning::kRoll, "left bank",
         [](S& s, double v) {
             s.height_m = 59.0;
             s.bank_rad = -v;
         },
         99.0 * deg, 101.0 * deg},
        {Warning::kRoll, "height",
         [](S& s, double v) {
             s.height_m = v;
             s.bank_rad = 2.0;
         },
         60.1, 59.9},
        {Warning::kOverG, "pull", [](S& s, double v) { s.load_factor = v; }, 3.9, 4.1},
        {Warning::kOverG, "pull in a jet",
         [](S& s, double v) {
             s.jet = true;
             s.load_factor = v;
         },
         3.4, 3.6},
        {Warning::kOverG, "push", [](S& s, double v) { s.load_factor = v; }, -1.4, -1.6},
        {Warning::kOverspeed, "speed", [](S& s, double v) { s.equivalent_speed_m_s = v; }, 199.0, 201.0},
        {Warning::kGear, "height",
         [](S& s, double v) {
             s.height_m = v;
             s.climb_m_s = -1.0;
             s.gear_extension = 0.0;
         },
         55.1, 54.9},
        {Warning::kGear, "climb",
         [](S& s, double v) {
             s.height_m = 50.0;
             s.climb_m_s = v;
             s.gear_extension = 0.5;
         },
         0.1, -0.1},
        {Warning::kSinkRate, "sink",
         [](S& s, double v) {
             s.height_m = 17.0;
             s.climb_m_s = v;
         },
         -6.9, -7.1},
        {Warning::kSinkRate, "height",
         [](S& s, double v) {
             s.height_m = v;
             s.climb_m_s = -8.0;
         },
         18.1, 17.9},
        {Warning::kWings, "bank",
         [](S& s, double v) {
             s.height_m = 11.0;
             s.bank_rad = v;
         },
         19.0 * deg, 21.0 * deg},
        {Warning::kWings, "height",
         [](S& s, double v) {
             s.height_m = v;
             s.bank_rad = 0.5;
         },
         12.1, 11.9},
        {Warning::kFlaps, "speed",
         [](S& s, double v) {
             s.flap_limit_m_s = 80.0;
             s.equivalent_speed_m_s = v;
         },
         79.0, 81.0},
    };
    for (const Row& row : rows) {
        CAPTURE(row.what, game::describe(row.expected));
        FlightSituation now = cruising();
        row.set(now, row.quiet);
        CHECK_FALSE(game::warning(now));
        row.set(now, row.loud);
        CHECK((game::warning(now) == row.expected));
        now.on_ground = true;
        CHECK_FALSE(game::warning(now));
    }
}

TEST_CASE("Only the most urgent warning is given", "[game][warnings]") {
    FlightSituation now = cruising(); // Everything at once, then without the most urgent one after the other.
    now.height_m = 10.0;
    now.angle_of_attack_rad = 0.3;
    now.ground_rise_m = 30.0;
    now.bank_rad = 2.0;
    now.load_factor = 5.0;
    now.equivalent_speed_m_s = 210.0;
    now.gear_extension = 0.0;
    now.climb_m_s = -9.0;
    now.flap_limit_m_s = 80.0;
    CHECK((game::warning(now) == Warning::kStall));
    now.angle_of_attack_rad = 0.0;
    CHECK((game::warning(now) == Warning::kPullUp));
    now.ground_rise_m = 0.0;
    CHECK((game::warning(now) == Warning::kRoll));
    now.bank_rad = 0.5;
    CHECK((game::warning(now) == Warning::kOverG));
    now.load_factor = 1.0;
    CHECK((game::warning(now) == Warning::kOverspeed));
    now.equivalent_speed_m_s = 100.0;
    CHECK((game::warning(now) == Warning::kGear));
    now.has_flown = false;
    CHECK((game::warning(now) == Warning::kSinkRate));
    now.climb_m_s = -1.0;
    CHECK((game::warning(now) == Warning::kWings));
    now.bank_rad = 0.0;
    CHECK((game::warning(now) == Warning::kFlaps));
    now.jet = true;
    CHECK_FALSE(game::warning(now));
}

TEST_CASE("The situation is read from the simulation", "[game][warnings]") {
    const auto f16 = configuration("f16c");
    auto start =
        game::flight_start(game::StartPlace::kAir, f16, halden(), airfield().frame(), airfield()).value();
    const auto level = game::situation(simulation::AircraftSimulation(f16, start.state), airfield(), true);
    CHECK_FALSE(game::warning(level));
    CHECK(level.jet);
    // 6 km from the middle the flat field is 6000^2 / 2R = 2.8 m above the ellipsoid; the start is on the
    // plane.
    CHECK_THAT(level.height_m, WithinAbs(600.0 - f16.origin_height_m, 0.1));
    CHECK_THAT(level.climb_m_s, WithinAbs(0.0, 0.01));
    CHECK_THAT(level.bank_rad, WithinAbs(0.0, 1e-6));
    // V = sqrt(2 m g / (rho S CLmax)); 0.9437 of sea level density at 600 m in the standard atmosphere.
    const double mass_kg = f16.empty_mass_kg + f16.payload_mass_kg + f16.fuel_capacity_kg;
    CHECK_THAT(
        level.stall_speed_m_s,
        WithinRel(std::sqrt(2.0 * mass_kg * 9.80665 / (1.225 * 0.9437 * f16.aero.area_m2 * f16.aero.cl_max)),
                  0.002));
    CHECK_THAT(level.equivalent_speed_m_s / level.speed_m_s, WithinAbs(std::sqrt(0.9437), 0.001));

    // The flap limit is that of the setting the flaps have reached.
    auto c172 = configuration("c172s");
    auto state = game::flight_start(game::StartPlace::kAir, c172, halden(), airfield().frame(), airfield())
                     .value()
                     .state;
    const auto limit_kt = [&](double flap_deg) {
        state.trailing_edge_flap_rad = glm::radians(flap_deg);
        return game::situation(simulation::AircraftSimulation(c172, state), airfield(), true).flap_limit_m_s *
               3600.0 / 1852.0;
    };
    CHECK(std::isinf(limit_kt(0.0)));
    CHECK_THAT(limit_kt(10.0), WithinAbs(110.0, 0.01));
    CHECK_THAT(limit_kt(15.0), WithinAbs(85.0, 0.01));
    CHECK_THAT(limit_kt(30.0), WithinAbs(85.0, 0.01));
}

TEST_CASE("Whoever follows the guide flies a circuit and arrives on the glide path", "[game][guide]") {
    for (const char* id : {"f16c", "f22a", "f18c", "f35a", "f15e", "c172s", "da40ng"}) {
        CAPTURE(id);
        const auto aircraft = configuration(id);
        CircuitGuide guide(aircraft, 3000.0, 0.0);
        // A point that turns with at most 25 degrees of bank and climbs or sinks with at most 5 degrees.
        game::CircuitPosition now{{0.0, -1380.0}, 0.0, 0.0, 1.0, true};
        double heading = 0.0;
        guide.update(now);
        CHECK((guide.leg() == Leg::kTakeoff));
        now = {{0.0, 0.0}, 20.0, aircraft.response.approach_m_s, 1.0, false};
        std::vector<Leg> legs;
        double farthest_m = 0.0;
        constexpr double kDt = 0.1;
        for (int i = 0; i < 20'000 && now.field_m.y < 1e6; ++i) {
            guide.update(now);
            if (legs.empty() || legs.back() != guide.leg()) {
                legs.push_back(guide.leg());
            }
            if (guide.leg() == Leg::kFinal && now.field_m.y > -1500.0 - 200.0) {
                break;
            }
            const auto target = guide.target();
            const double turn = std::remainder(target.heading_rad - heading, 2.0 * std::numbers::pi);
            const double bank = std::clamp(3.0 * turn, -glm::radians(25.0), glm::radians(25.0));
            now.speed_m_s += std::clamp(target.speed_m_s - now.speed_m_s, -kDt, kDt);
            heading += 9.80665 * std::tan(bank) / now.speed_m_s * kDt;
            now.height_m +=
                now.speed_m_s * kDt * std::clamp((target.height_m - now.height_m) / 100.0, -0.087, 0.087);
            now.field_m += now.speed_m_s * kDt * glm::dvec2(std::sin(heading), std::cos(heading));
            farthest_m = std::max(farthest_m, glm::length(now.field_m));
        }
        CHECK((legs == std::vector{Leg::kClimb, Leg::kCrosswind, Leg::kDownwind, Leg::kBase, Leg::kFinal}));
        CHECK(farthest_m < 15'000.0);                    // A circuit stays near the field.
        CHECK_THAT(now.field_m.x, WithinAbs(0.0, 22.5)); // Over the runway's width.
        // 200 m before the threshold the path is 500 m * tan 3 deg = 26 m high; lagging behind it is allowed.
        CHECK_THAT(now.height_m, WithinAbs(26.2, 10.0));

        now.on_ground = true;
        guide.update(now);
        CHECK((guide.leg() == Leg::kRollout));
        now.speed_m_s = 0.5;
        guide.update(now);
        CHECK((guide.leg() == Leg::kDone));
    }
}

TEST_CASE("The guide gives altitudes above the sea, as the altimeter shows them", "[game][guide]") {
    // Kamen lies at 900 m, 2,953 ft: 1,500 ft above it are 4,453 ft.
    CircuitGuide guide(configuration("f16c"), 2500.0, glm::radians(180.0), 900.0);
    guide.update({{0.0, 1000.0}, 80.0, 90.0, 0.0, false});
    CHECK(guide.prompt() == "Climb straight ahead, heading 180, to 4450 ft");
}

TEST_CASE("The guide leaves time to line up below the glide path", "[game][guide]") {
    for (const char* id : {"f16c", "f22a", "f18c", "f35a", "f15e", "c172s", "da40ng"}) {
        CAPTURE(id);
        const auto aircraft = configuration(id);
        const CircuitGuide guide(aircraft, 3000.0, 0.0);
        const double path_m = 0.6 * guide.height_m() / std::tan(glm::radians(3.0)) - 300.0;
        // The base leg turns onto the line where final begins: 20 s of level flight before the path.
        CircuitGuide flown = guide; // It moves on by one leg at a time.
        flown.update({{0.0, 1600.0}, guide.height_m(), 60.0, 1.0, false});
        flown.update({{0.0, 1600.0}, guide.height_m(), 60.0, 1.0, false});
        flown.update({{-guide.width_m(), 0.0}, guide.height_m(), 60.0, 1.0, false});
        REQUIRE((flown.leg() == Leg::kDownwind));
        const double level_m = 20.0 * aircraft.response.approach_m_s;
        flown.update(
            {{-guide.width_m(), -1500.0 - path_m - level_m + 1.0}, guide.height_m(), 60.0, 1.0, false});
        CHECK((flown.leg() == Leg::kDownwind));
        flown.update(
            {{-guide.width_m(), -1500.0 - path_m - level_m - 1.0}, guide.height_m(), 60.0, 1.0, false});
        CHECK((flown.leg() == Leg::kBase));
    }
}

TEST_CASE("Whoever does only what the words say arrives over the runway", "[game][guide]") {
    // The pilot reads heading and altitude from the text and has instruments, but knows no positions. Kamen's
    // elevation, so that heights above the field and above the sea cannot be mixed up.
    constexpr double kElevationM = 900.0;
    constexpr double kFoot = 0.3048;
    const auto number_before = [](const std::string& text, std::string_view unit) -> std::optional<double> {
        const auto end = text.find(unit);
        if (end == std::string::npos) {
            return std::nullopt;
        }
        auto begin = end;
        while (begin > 0 && text[begin - 1] >= '0' && text[begin - 1] <= '9') {
            --begin;
        }
        return std::stod(text.substr(begin, end - begin));
    };
    for (const char* id : {"f16c", "c172s"}) {
        CAPTURE(id);
        const auto aircraft = configuration(id);
        CircuitGuide guide(aircraft, 3000.0, glm::radians(90.0), kElevationM);
        game::CircuitPosition now{{0.0, 0.0}, 20.0, aircraft.response.approach_m_s, 1.0, false};
        double heading_deg = 90.0;
        double wanted_heading_deg = 90.0;
        double wanted_ft = 0.0;
        double wanted_m_s = now.speed_m_s;
        double slope = 0.0;
        bool sank_early = false;
        constexpr double kDt = 0.1;
        for (int i = 0; i < 20'000; ++i) {
            guide.update(now);
            if (guide.leg() == Leg::kFinal && now.field_m.y > -1500.0 - 200.0) {
                break;
            }
            if (i % 10 == 0) { // Once a second is as fast as anyone reads.
                const std::string says = guide.prompt();
                if (says.find("Raise the gear") != std::string::npos) {
                    now.gear_extension = 0.0;
                    slope = 0.087;
                } else if (says.find("Lower the gear") != std::string::npos) {
                    now.gear_extension = 1.0;
                }
                if (const auto at = says.find("heading "); at != std::string::npos) {
                    wanted_heading_deg = std::stod(says.substr(at + 8, 3));
                }
                if (const auto speed_kt = number_before(says, " kt")) {
                    wanted_m_s = *speed_kt * 1852.0 / 3600.0;
                }
                if (const auto altitude_ft = number_before(says, " ft")) {
                    wanted_ft = *altitude_ft;
                    slope =
                        std::clamp((wanted_ft * kFoot - kElevationM - now.height_m) / 100.0, -0.087, 0.087);
                } else if (says.find("glide path") != std::string::npos) {
                    slope = -std::tan(glm::radians(3.0));
                } else if (says.find("too high") != std::string::npos) {
                    slope = -std::tan(glm::radians(4.0));
                } else if (says.find("too low") != std::string::npos) {
                    slope = 0.0;
                    sank_early = sank_early || now.height_m < 15.0;
                }
            }
            const double turn = std::remainder(wanted_heading_deg - heading_deg, 360.0);
            const double bank = std::clamp(glm::radians(3.0 * turn), -glm::radians(25.0), glm::radians(25.0));
            now.speed_m_s += std::clamp(wanted_m_s - now.speed_m_s, -kDt, kDt);
            heading_deg += glm::degrees(9.80665 * std::tan(bank) / now.speed_m_s * kDt);
            now.height_m += now.speed_m_s * kDt * slope;
            const double from_runway = glm::radians(heading_deg - 90.0);
            now.field_m += now.speed_m_s * kDt * glm::dvec2(std::sin(from_runway), std::cos(from_runway));
        }
        REQUIRE((guide.leg() == Leg::kFinal));
        CHECK_FALSE(sank_early);
        CHECK_THAT(now.field_m.x, WithinAbs(0.0, 22.5)); // Over the runway's width.
        CHECK_THAT(now.height_m, WithinAbs(26.2, 10.0)); // As in the test with exact targets.
    }
}

TEST_CASE("Lined up means that the runway is ahead", "[game][guide]") {
    CircuitGuide guide(configuration("f16c"), 3000.0, glm::radians(90.0));
    guide.update({{0.0, 1600.0}, 300.0, 80.0, 1.0, false}); // One leg at a time.
    guide.update({{0.0, 1600.0}, 300.0, 80.0, 1.0, false});
    guide.update({{-20'000.0, 0.0}, 450.0, 80.0, 1.0, false});
    guide.update({{-20'000.0, -20'000.0}, 450.0, 80.0, 1.0, false});
    const auto says = [&](double right_m, double before_threshold_m) {
        guide.update({{right_m, -1500.0 - before_threshold_m}, 200.0, 80.0, 1.0, false});
        REQUIRE((guide.leg() == Leg::kFinal));
        return guide.prompt();
    };
    CHECK_THAT(says(20.0, 5000.0), ContainsSubstring("lined up"));
    CHECK_THAT(says(65.0, 5000.0), ContainsSubstring("go left"));
    CHECK_THAT(says(-65.0, 5000.0), ContainsSubstring("go right"));
    CHECK_THAT(says(18.0, 100.0), ContainsSubstring("go left")); // Still over the runway's 22.5 m.
    // A correction of 3 degrees is said, not rounded away.
    CHECK_THAT(says(60.0, 5000.0), !ContainsSubstring("heading 090"));
}

TEST_CASE("The guide says what this aircraft needs, with its keys", "[game][guide]") {
    CircuitGuide jet(configuration("f16c"), 3000.0, glm::radians(90.0));
    CHECK_THAT(jet.prompt(), ContainsSubstring("full throttle"));
    jet.update({{0.0, 0.0}, 0.0, 75.0, 1.0, true});
    CHECK_THAT(jet.prompt(), ContainsSubstring("raise the nose"));
    jet.update({{0.0, 800.0}, 50.0, 90.0, 1.0, false});
    CHECK_THAT(jet.prompt(), ContainsSubstring("gear with <G>"));
    jet.update({{0.0, 1000.0}, 80.0, 90.0, 0.0, false});
    CHECK(jet.prompt() == "Climb straight ahead, heading 090, to 1500 ft");
    jet.update({{0.0, 1600.0}, 300.0, 90.0, 0.0, false});
    CHECK(jet.prompt() == "Turn left to heading 360, level at 1500 ft, 195 kt");

    // Flaps only where there is a lever, gear only where it moves.
    CircuitGuide trainer(configuration("c172s"), 3000.0, 0.0);
    std::set<std::string> prompts;
    trainer.update({{0.0, 1600.0}, 200.0, 40.0, 1.0, false});
    for (const glm::dvec2 place :
         {glm::dvec2(0.0, 1600.0), glm::dvec2(-2000.0, 0.0), glm::dvec2(-1200.0, -8000.0),
          glm::dvec2(-100.0, -5000.0), glm::dvec2(60.0, -4000.0)}) {
        trainer.update({place, 200.0, 40.0, 1.0, false});
        prompts.insert(trainer.prompt());
        CHECK_THAT(trainer.prompt(), !ContainsSubstring("gear"));
    }
    CHECK((trainer.leg() == Leg::kFinal));
    CHECK(std::ranges::any_of(
        prompts, [](const auto& p) { return p.find("flaps down with ]") != std::string::npos; }));
    CHECK_THAT(trainer.prompt(), ContainsSubstring("go left"));

    trainer.update({{0.0, 100.0}, 60.0, 40.0, 1.0, false}); // Over the runway and still flying.
    CHECK((trainer.leg() == Leg::kClimb));
}

TEST_CASE("The flight knows once it has flown", "[game][warnings]") {
    const auto f16 = configuration("f16c");
    const auto start =
        game::flight_start(game::StartPlace::kAir, f16, halden(), airfield().frame(), airfield()).value();
    auto flight = game::Flight::create(f16, start, airfield().frame()).value();
    CHECK_FALSE(flight.has_flown());
    for (int step = 0; step < 200; ++step) {
        flight.step(start.levers, airfield());
    }
    CHECK(flight.has_flown());
    flight.restart();
    CHECK_FALSE(flight.has_flown());
}
