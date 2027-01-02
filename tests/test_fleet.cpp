// What has to hold for every aircraft that was built for Circuit: airframe, cockpit, stores and performance.
// The F-16C came from elsewhere and has its own tests, on which these are modelled.

#include "aircraft/aircraft_definition.h"
#include "aircraft/model_pose.h"
#include "aircraft/stores.h"
#include "engine/core/file.h"
#include "engine/core/sha256.h"
#include "game/canopy.h"
#include "game/cockpit_design.h"
#include "game/cockpit_displays.h"
#include "game/detail_level.h"
#include "game/flight.h"
#include "game/flight_start.h"
#include "game/glass_displays.h"
#include "game/pilot_head.h"
#include "game/store_meshes.h"
#include "halden.h"
#include "simulation/aerodynamics.h"
#include "simulation/propulsion.h"
#include "simulation/standard_atmosphere.h"
#include "world/airfield.h"

#include <algorithm>
#include <array>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>
#include <string>
#include <vector>

using namespace circuit;
using aircraft::Loadout;
using aircraft::Station;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using game::CockpitPart;

namespace {

struct Known {
    std::string id;
    /// The cockpit is inside this box, which is inside the skin and the canopy of the model.
    glm::vec3 cockpit_low;
    glm::vec3 cockpit_high;
    /// Mach numbers in level flight at 40,000 ft, clean and with half the fuel.
    double dry_mach;
    double wet_mach;
};
const std::array kFleet{
    // Fact sheets: "Mach two class with supercruise capability", more than Mach 1.5 without afterburner.
    Known{"f22a", {-0.58F, 0.02F, -8.60F}, {0.58F, 1.32F, -5.35F}, 1.5, 2.0},
    // Navy fact file: "Mach 1.7+". It does not cruise faster than sound.
    Known{"f18c", {-0.58F, 0.22F, -7.10F}, {0.58F, 1.45F, -3.40F}, 0.9, 1.75},
    // Fact sheet: Mach 2.5 class, which is for a clean aircraft; this one keeps its conformal tanks.
    Known{"f15e", {-0.60F, 0.45F, -7.90F}, {0.60F, 1.80F, -4.10F}, 0.9, 2.3},
    // Fact sheet: Mach 1.6.
    Known{"f35a", {-0.58F, -0.05F, -7.80F}, {0.58F, 1.32F, -4.55F}, 0.9, 1.6},
};

std::filesystem::path folder(const std::string& id) {
    return std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft" / id;
}

aircraft::AircraftDefinition definition(const std::string& id) {
    return aircraft::load_aircraft_definition(folder(id) / "aircraft.cfg").value();
}

const world::FlatAirfieldSurface& airfield() {
    static const world::FlatAirfieldSurface surface({0.0, -2.6, 0.0}, world::RunwayDefinition{});
    return surface;
}

/// Full afterburner down the runway, and back stick from 80 m/s. Zero if it never left the ground.
double seconds_to_lift_off(const simulation::AircraftConfiguration& aircraft) {
    const auto start =
        game::flight_start(game::StartPlace::kRunway, aircraft, halden(), airfield().frame(), airfield())
            .value();
    auto flight = game::Flight::create(aircraft, start, airfield().frame()).value();
    simulation::AircraftControls controls;
    controls.throttle = 1.0;
    for (int step = 1; step <= 60 * 45; ++step) {
        const auto& state = flight.simulation().state();
        const double speed = glm::length(state.velocity_ecef_m_s);
        controls.pitch = speed > 80.0 && state.angle_of_attack_rad < glm::radians(11.0) ? 0.5 : 0.0;
        flight.step(controls, airfield());
        if (flight.crash()) {
            return 0.0;
        }
        if (!flight.simulation().state().on_ground) {
            return step / 60.0;
        }
    }
    return 0.0;
}

/// The fastest level flight at a throttle setting.
double level_mach(const simulation::AircraftConfiguration& c, double throttle, double height_m) {
    const auto air = simulation::standard_atmosphere(height_m);
    simulation::AircraftState state;
    state.fuel_kg = c.fuel_capacity_kg / 2.0;
    state.gear_extension = 0.0;
    for (double mach = 3.0; mach > 0.5; mach -= 0.01) {
        const double speed = mach * air.speed_of_sound_m_s;
        const double pressure_area = 0.5 * air.air_density_kg_m3 * speed * speed * c.aero.area_m2;
        const double cl = simulation::mass_kg(c, state) * simulation::kStandardGravityM_s2 / pressure_area;
        if (simulation::engine_output(c, throttle, air.air_density_kg_m3, speed).thrust_n >
            pressure_area * simulation::drag_coefficient(c, state, cl, mach)) {
            return mach;
        }
    }
    return 0.0;
}

} // namespace

TEST_CASE("Each aircraft reaches its published speeds and can fly", "[fleet]") {
    for (const Known& known : kFleet) {
        CAPTURE(known.id);
        const auto c = definition(known.id).configuration;
        constexpr double kFortyThousandFeetM = 12'192.0;
        // The simulation's drag is a simple curve, so 10%.
        CHECK(level_mach(c, 0.9, kFortyThousandFeetM) > known.dry_mach);
        CHECK_THAT(level_mach(c, 1.0, kFortyThousandFeetM), WithinRel(known.wet_mach, 0.1));
        for (const auto& preset : aircraft::loadout_presets(aircraft::carriage_of(known.id))) {
            CAPTURE(preset.id);
            const auto loaded = aircraft::with_loadout(c, preset.loadout);
            const double lift_off_s = seconds_to_lift_off(loaded);
            CHECK(lift_off_s > 0.0);
            CHECK(lift_off_s < 40.0);
            CHECK(
                game::flight_start(game::StartPlace::kAir, loaded, halden(), airfield().frame(), airfield()));
        }
    }
}

TEST_CASE("Each airframe has its parts at every level of detail", "[fleet]") {
    const auto document = core::read_file(CIRCUIT_SOURCE_DIR "/docs/engineering/ASSET_PIPELINE.md").value();
    for (const Known& known : kFleet) {
        const auto model = definition(known.id).model;
        const auto files = game::detail_files(folder(known.id) / model.file);
        REQUIRE(files.size() == 3);
        std::vector<std::string> parts;
        for (const auto& part : model.surfaces) {
            parts.push_back(part.node);
        }
        for (const auto& part : model.gear) {
            parts.push_back(part.node);
        }
        for (const auto& part : model.bays) {
            parts.push_back(part.node);
        }
        CHECK(parts.size() >= 20);
        for (const auto& file : files) {
            CAPTURE(file);
            const auto bytes = core::read_file(file).value();
            const std::string text(bytes.begin(), bytes.end());
            for (const std::string& part : parts) {
                CHECK_THAT(text, ContainsSubstring('"' + part + '"'));
            }
            CHECK_THAT(std::string(document.begin(), document.end()),
                       ContainsSubstring(core::sha256_hex(bytes)));
        }
    }
}

TEST_CASE("Each nose leg folds forward into its bay", "[fleet]") {
    for (const Known& known : kFleet) {
        CAPTURE(known.id);
        const auto model = definition(known.id).model;
        const auto leg = std::ranges::find(model.gear, "Gear_Nose", &aircraft::GearPart::node);
        const auto wheel = std::ranges::find(model.gear, "Wheel_Nose", &aircraft::GearPart::node);
        REQUIRE(leg != model.gear.end());
        REQUIRE(wheel != model.gear.end());
        simulation::AircraftState state;
        state.gear_extension = 0.0;
        const glm::dvec3 stowed(aircraft::gear_rotation(*leg, state) * glm::dvec4(wheel->pivot, 1.0));
        // The wind helps a leg that fell forward to lock, so both retract that way. The nose is along -Z.
        const double length_m = glm::distance(leg->pivot, wheel->pivot);
        CHECK(stowed.z < leg->pivot.z - 0.9 * length_m);
        CHECK(stowed.y > leg->pivot.y - 0.1);
    }
}

TEST_CASE("Each nose wheel turns where the pedals point", "[fleet]") {
    for (const Known& known : kFleet) {
        CAPTURE(known.id);
        const auto model = definition(known.id).model;
        const auto wheel = std::ranges::find(model.gear, "Wheel_Nose", &aircraft::GearPart::node);
        REQUIRE(wheel != model.gear.end());
        const glm::dmat4 body = aircraft::body_from_model(model);
        const auto moved = [&](const glm::dvec3& ahead_body, double angle_rad) {
            simulation::AircraftState state;
            state.nose_wheel_rad = angle_rad;
            const glm::dvec4 ahead = glm::inverse(body) * glm::dvec4(ahead_body, 0.0);
            return glm::dvec3(body * aircraft::gear_rotation(*wheel, state) * ahead);
        };
        const glm::dvec3 nose(0.0, 0.0, -1.0);
        CHECK(glm::distance(moved(nose, 0.0), nose) < 1e-9);
        const glm::dvec3 right = moved(nose, 0.5);
        CHECK_THAT(std::atan2(right.x, -right.z), WithinAbs(0.5, 0.05)); // The leg of the F-16C leans.
        CHECK(moved(nose, -0.5).x < 0.0);
    }
}

TEST_CASE("Each cockpit is built inside its fuselage", "[fleet]") {
    for (const Known& known : kFleet) {
        CAPTURE(known.id);
        const game::CockpitDesign& design = game::cockpit_design(known.id);
        std::vector<core::MeshData> meshes{design.structure(),
                                           game::cockpit_switches(design, game::untouched(design)),
                                           design.display_faces()};
        if (design.canopy != nullptr) {
            meshes.push_back(design.canopy());
        }
        for (const CockpitPart part : design.parts) {
            meshes.push_back(design.part(part));
        }
        for (std::size_t mesh = 0; mesh < meshes.size(); ++mesh) {
            CAPTURE(mesh);
            REQUIRE_FALSE(meshes[mesh].indices.empty());
            REQUIRE(meshes[mesh].normals.size() == meshes[mesh].positions.size());
            // The renderer refuses a mesh whose arrays differ in length.
            REQUIRE(meshes[mesh].uvs.size() == meshes[mesh].positions.size());
            REQUIRE(
                (meshes[mesh].colors.empty() || meshes[mesh].colors.size() == meshes[mesh].positions.size()));
            CHECK(std::ranges::all_of(meshes[mesh].positions, [&](const glm::vec3& at) {
                return glm::all(glm::greaterThan(at, known.cockpit_low)) &&
                       glm::all(glm::lessThan(at, known.cockpit_high));
            }));
        }
    }
}

TEST_CASE("Each pilot can see and reach every control, and no two are in one place", "[fleet]") {
    for (const Known& known : kFleet) {
        CAPTURE(known.id);
        const game::CockpitDesign& design = game::cockpit_design(known.id);
        std::vector<glm::dvec3> eyes;
        for (const double x : {0.0, game::PilotHead::kLowestLeanM.x, game::PilotHead::kHighestLeanM.x}) {
            for (const double y : {0.0, -0.15, game::PilotHead::kLowestLeanM.y}) {
                for (const double z : {0.0, -0.15, game::PilotHead::kLowestLeanM.z}) {
                    eyes.push_back(design.eye_body_m + glm::dvec3(x, y, z));
                }
            }
        }
        for (std::size_t i = 0; i < design.items.size(); ++i) {
            const game::CockpitItem& item = design.items[i];
            if (!game::is_movable(item.kind)) {
                continue;
            }
            CAPTURE(i, item.text, item.x_mm, item.y_mm);
            for (std::size_t j = i + 1; j < design.items.size(); ++j) {
                const game::CockpitItem& other = design.items[j];
                if (game::is_movable(other.kind) && other.surface == item.surface) {
                    REQUIRE(std::hypot(item.x_mm - other.x_mm, item.y_mm - other.y_mm) > 9.5);
                }
            }
            const glm::dvec3 place(design.body_from_surface(item.surface) *
                                   glm::dvec4(item.x_mm / 1000.0, item.y_mm / 1000.0, 0.006, 1.0));
            CHECK(std::ranges::any_of(eyes, [&](const glm::dvec3& eye) {
                const auto target = game::cockpit_target(design, eye, glm::normalize(place - eye), 1.0);
                return target && !target->gear_handle && target->item == i;
            }));
        }
        // The wheel at the end of the gear handle, up and down.
        const core::MeshData light = design.part(CockpitPart::kGearHandleLight);
        const auto [low, high] = std::ranges::minmax(light.positions, {}, &glm::vec3::y);
        for (const double handle : {0.0, 1.0}) {
            game::CockpitReadings r;
            r.hands.gear_handle = handle;
            const glm::dvec3 wheel(design.part_pose(CockpitPart::kGearHandleLight, r, 0.0).motion *
                                   glm::dvec4((glm::dvec3(low) + glm::dvec3(high)) / 2.0, 1.0));
            const auto target = game::cockpit_target(design, design.eye_body_m,
                                                     glm::normalize(wheel - design.eye_body_m), handle);
            CHECK((target && target->gear_handle));
        }
        // From rest the parts stay where they are drawn.
        for (const CockpitPart part : {CockpitPart::kStick, CockpitPart::kPedalLeft}) {
            const glm::dmat4 motion = design.part_pose(part, {}, 0.0).motion;
            CHECK_THAT(glm::length(motion[3]), WithinAbs(1.0, 1e-9));
        }
    }
}

TEST_CASE("The keys of a glass cockpit change its displays", "[fleet]") {
    for (const Known& known : kFleet) {
        CAPTURE(known.id);
        const game::CockpitDesign& design = game::cockpit_design(known.id);
        const auto c = definition(known.id).configuration;
        const Loadout load = aircraft::loadout_presets(aircraft::carriage_of(known.id)).front().loadout;
        const auto start =
            game::flight_start(game::StartPlace::kAir, c, halden(), airfield().frame(), airfield()).value();
        game::CockpitReadings r = game::cockpit_readings(c, start.state, {}, load);
        std::vector<int> pages(design.first_pages.begin(), design.first_pages.end());
        const core::Image first = design.displays(r, 12.0, pages);
        CHECK(design.displays(r, 12.0, pages).rgba == first.rgba);
        CHECK_FALSE(design.page_keys.empty());
        // With a destination the pages shown at first lead there.
        r.route = {{"ENTRY", 0.7, 12'000.0, 1600.0}, {"DOWNWIND", 1.0, 15'000.0, 1600.0}};
        CHECK(design.displays(r, 12.0, pages).rgba != first.rgba);
        r.route.clear();
        for (const game::PageKey& key : design.page_keys) {
            CAPTURE(key.item, key.display, key.page);
            REQUIRE(key.item < design.items.size());
            CHECK(design.items[key.item].text == game::kPageKeys.at(static_cast<std::size_t>(key.page)));
            std::vector<int> other = pages;
            other.at(key.display) = key.page;
            CHECK((design.displays(r, 12.0, other).rgba != first.rgba) == (other != pages));
        }
        if (!definition(known.id).model.bays.empty()) {
            r.bay_opening = 1.0;
            CHECK(design.displays(r, 12.0, pages).rgba != first.rgba);
        }
    }
}

TEST_CASE("The small pages of the F-35A follow what they show", "[fleet]") {
    const auto picture = [](game::GlassPage page, const game::CockpitReadings& r) {
        const std::array displays{game::GlassDisplay{
            game::Surface::kMain, {0.0, 0.0}, {62.0, 47.0}, {0, 0}, {152, 115}, page, false}};
        const std::array pages{static_cast<int>(page)};
        return game::glass_pictures(displays, {152, 115}, 1, r, 12.0, pages).rgba;
    };
    game::CockpitReadings before;
    before.airspeed_kt = 300.0;
    before.full_fuel_lb = 18000.0;
    before.fuel_lb = 9000.0;
    const auto changes = [&](game::GlassPage page, auto change) {
        game::CockpitReadings after = before;
        change(after);
        return picture(page, after) != picture(page, before);
    };
    using Page = game::GlassPage;
    using Readings = game::CockpitReadings;
    CHECK(changes(Page::kStatusStrip, [](Readings& r) { r.fuel_lb = 1000.0; }));
    CHECK(changes(Page::kStatusStrip, [](Readings& r) { r.gear_extension = 0.0; }));
    CHECK(changes(Page::kFlightControls, [](Readings& r) { r.hands.roll = 1.0; }));
    CHECK(changes(Page::kFlightControls, [](Readings& r) { r.hook = 1.0; }));
    CHECK(changes(Page::kNavigation, [](Readings& r) { r.heading_rad = 1.0; }));
    CHECK(changes(Page::kSmallAttitude, [](Readings& r) { r.bank_rad = 0.5; }));
    CHECK(changes(Page::kSmallEngine, [](Readings& r) { r.engine_rpm_percent = 90.0; }));
    CHECK(changes(Page::kSmallStores, [](Readings& r) { r.bay_opening = 1.0; }));
    CHECK(changes(Page::kSmallFuel, [](Readings& r) { r.fuel_lb = 1000.0; }));
}

TEST_CASE("The round instruments of the F-15E follow what they show", "[fleet]") {
    const auto picture = [](game::GlassPage page, const game::CockpitReadings& r, double local_time_h) {
        const std::array displays{game::GlassDisplay{
            game::Surface::kMain, {0.0, 0.0}, {45.0, 45.0}, {0, 0}, {100, 100}, page, false}};
        const std::array pages{static_cast<int>(page)};
        return game::glass_pictures(displays, {100, 100}, 2, r, local_time_h, pages).rgba;
    };
    game::CockpitReadings before;
    before.fuel_lb = 9000.0;
    const auto changes = [&](game::GlassPage page, auto change) {
        game::CockpitReadings after = before;
        change(after);
        return picture(page, after, 12.0) != picture(page, before, 12.0);
    };
    using Page = game::GlassPage;
    using Readings = game::CockpitReadings;
    CHECK(changes(Page::kAngleOfAttackDial, [](Readings& r) { r.angle_of_attack_deg = 12.0; }));
    CHECK(changes(Page::kCabinDial, [](Readings& r) { r.cabin_altitude_ft = 8000.0; }));
    CHECK(changes(Page::kFuelDial, [](Readings& r) { r.fuel_lb = 3000.0; }));
    CHECK(changes(Page::kEngineDigits, [](Readings& r) { r.engine_rpm_percent = 90.0; }));
    CHECK(picture(Page::kClockDial, before, 12.0) != picture(Page::kClockDial, before, 15.5));
    // Twelve hours later both hands are where they were.
    CHECK(picture(Page::kClockDial, before, 3.5) == picture(Page::kClockDial, before, 15.5));
}

TEST_CASE("Each aircraft carries only what fits, and clear of the ground", "[fleet]") {
    for (const Known& known : kFleet) {
        CAPTURE(known.id);
        const aircraft::Carriage& carriage = aircraft::carriage_of(known.id);
        REQUIRE(carriage.aircraft_id == known.id);
        const auto c = definition(known.id).configuration;
        const Loadout empty(carriage);
        CHECK(game::store_mesh(empty).indices.empty());
        for (const auto& preset : aircraft::loadout_presets(carriage)) {
            CAPTURE(preset.id);
            CHECK(aircraft::loadout_from_text(preset.id, carriage).value() == preset.loadout);
            CHECK(aircraft::loadout_from_text(aircraft::text_of(preset.loadout), carriage).value() ==
                  preset.loadout);
            CHECK(std::ranges::none_of(aircraft::remarks(c, preset.loadout),
                                       [](const auto& remark) { return remark.forbidden; }));
        }
        CHECK_THAT(aircraft::loadout_from_text("nonsense", carriage).error().message,
                   ContainsSubstring(std::string(carriage.example)));
        for (const aircraft::StoreFit& fit : carriage.fits) {
            for (std::size_t i = 0; i < empty.station_count() && fit.type != nullptr; ++i) {
                Loadout one(carriage);
                one.set(static_cast<Station>(i), fit);
                if (one == empty) {
                    continue;
                }
                CAPTURE(fit.code, i);
                const core::MeshData mesh = game::store_mesh(one);
                REQUIRE_FALSE(mesh.indices.empty());
                const auto lowest = std::ranges::min(mesh.positions, {}, &glm::vec3::y).y;
                CHECK(static_cast<double>(lowest) > 0.15 - c.origin_height_m);
                if (carriage.stations[i].mounting == aircraft::Mounting::kBay) {
                    CHECK(one.drag_area_m2() == 0.0);
                }
            }
        }
    }
}

TEST_CASE("The symbols in the helmet lie on the world wherever the pilot looks", "[fleet]") {
    const game::CockpitDesign& design = game::cockpit_design("f35a");
    REQUIRE(design.has_helmet_display);
    game::CockpitReadings r;
    r.velocity_body_m_s = {0.0, 0.0, -150.0};
    const auto looking = [&](double left_deg, const glm::dvec3& lean) {
        return glm::rotate(glm::translate(glm::dmat4(1.0), design.eye_body_m + lean), glm::radians(left_deg),
                           glm::dvec3(0.0, 1.0, 0.0));
    };
    for (const glm::dvec3& lean : {glm::dvec3(0.0), glm::dvec3(0.1, -0.05, -0.2)}) {
        // Ahead the glass stays level with the nose, so that a small turn of the head moves no symbol.
        for (const double turn_deg : {0.0, 10.0}) {
            const glm::dmat4 motion = game::helmet_motion(looking(turn_deg, lean), design.eye_body_m);
            CHECK(glm::length(glm::dvec3(motion[2]) - glm::dvec3(0.0, 0.0, 1.0)) < 1e-12);
        }
        const auto down = [&](double deg) {
            return game::helmet_shows(
                glm::rotate(looking(40.0, lean), glm::radians(-deg), glm::dvec3(1.0, 0.0, 0.0)));
        };
        CHECK(down(10.0));
        CHECK_FALSE(down(35.0)); // At the instruments.
        // Level flight, looking 70 degrees to the left at a runway there, one degree above the horizon.
        const glm::dmat4 body_from_eye = looking(70.0, lean);
        const glm::dmat4 motion = game::helmet_motion(body_from_eye, design.eye_body_m);
        const game::HudGlass glass = game::moved(design.hud, motion);
        const glm::dvec3 eye(body_from_eye[3]);
        const glm::dvec3 look = -glm::dvec3(body_from_eye[2]);
        CHECK(glm::distance(glass.center, eye) < 0.3);
        CHECK(glm::dot(glm::normalize(glass.center - eye), look) > std::cos(glm::radians(5.0)));

        const auto ink = [&](const core::Image& image, const glm::dvec2& at) {
            REQUIRE(at.x > 2.0);
            REQUIRE(at.y > 2.0);
            REQUIRE(at.x < image.width - 2.0);
            REQUIRE(at.y < image.height - 2.0);
            return image
                .rgba[4 * (static_cast<std::size_t>(at.y) * image.width + static_cast<std::size_t>(at.x)) +
                      3];
        };
        const glm::dvec3 aside =
            glm::angleAxis(glm::radians(64.0), glm::dvec3(0.0, 1.0, 0.0)) * glm::dvec3(0.0, 0.0, -1.0);
        const core::Image image = game::head_up_display(r, eye, glass, glm::dmat3(motion));
        CHECK(ink(image, game::on_head_up_display(eye, aside, glass)) > 128); // The horizon.

        r.runway = game::RunwaySight{};
        r.runway->direction_body = glm::normalize(look + glm::dvec3(0.0, -0.02, 0.0));
        const core::Image with_runway = game::head_up_display(r, eye, glass, glm::dmat3(motion));
        // Half way along an edge of the diamond, whose tips are 11 pixels from its middle.
        const glm::dvec2 edge =
            game::on_head_up_display(eye, r.runway->direction_body, glass) + glm::dvec2(5.5, 5.5);
        CHECK(ink(image, edge) < 128);
        CHECK(ink(with_runway, edge) > 128);
        r.runway.reset();
    }
}

TEST_CASE("Every jet's canopy opens upwards, clear of the cockpit", "[fleet][canopy]") {
    for (const Known& known : kFleet) {
        CAPTURE(known.id);
        const auto model = aircraft::load_aircraft_definition(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                              "assets/aircraft" / known.id / "aircraft.cfg")
                               .value()
                               .model;
        REQUIRE(model.canopy);
        const glm::dmat4 body = aircraft::body_from_model(model);
        const auto moved = [&](const glm::dvec3& at, double opening) {
            return glm::dvec3(body * aircraft::bay_rotation(*model.canopy, opening) * glm::inverse(body) *
                              glm::dvec4(at, 1.0));
        };
        // Half a metre above the eyes there is glass in all of them.
        const glm::dvec3 above = game::cockpit_design(known.id).eye_body_m + glm::dvec3(0.0, 0.5, 0.0);
        CHECK(glm::distance(moved(above, 0.0), above) < 1e-9);
        CHECK(moved(above, 1.0).y > above.y + 0.25);
        CHECK(moved(above, 0.5).y > above.y + 0.12);
        CHECK_THAT(moved(above, 1.0).x, WithinAbs(above.x, 1e-9));
    }
}

TEST_CASE("The canopy opens on the ground only, and shuts when the aircraft gets fast", "[canopy]") {
    game::Canopy canopy;
    simulation::AircraftState state;
    state.on_ground = false;
    CHECK_FALSE(canopy.toggle(state));
    state.on_ground = true;
    state.velocity_ecef_m_s = {0.0, 60.0, 0.0};
    CHECK_FALSE(canopy.toggle(state));
    state.velocity_ecef_m_s = {0.0, 10.0, 0.0};
    REQUIRE(canopy.toggle(state));
    canopy.move(state, game::Canopy::kTravelTimeS / 2.0);
    CHECK_THAT(canopy.opening(), WithinAbs(0.5, 1e-9));
    canopy.move(state, game::Canopy::kTravelTimeS);
    CHECK(canopy.opening() == 1.0);
    state.velocity_ecef_m_s = {0.0, 31.0, 0.0}; // On the way to takeoff.
    canopy.move(state, 1.0);
    CHECK_FALSE(canopy.open());
    canopy.move(state, game::Canopy::kTravelTimeS);
    CHECK(canopy.opening() == 0.0);
}
