#include "aircraft/aircraft_definition.h"
#include "game/air_effects.h"
#include "game/cloud_cover.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <numbers>
#include <string>

using namespace circuit;
using game::AirEffects;
using game::AirShow;
using game::CloudCover;
using game::MoistAir;

namespace {

const simulation::LocalFrame kFrame({0.3, 0.5, 0.0});

aircraft::AircraftDefinition jet(const std::string& id) {
    auto loaded = aircraft::load_aircraft_definition(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                     "assets/aircraft" / id / "aircraft.cfg");
    REQUIRE(loaded);
    return std::move(loaded).value();
}

/// Level and northbound, at the angle of attack that gives `load` times the weight of `mass_kg`.
simulation::AircraftState flying(const aircraft::AircraftDefinition& type, double height_m, double speed_m_s,
                                 double density_kg_m3, double load, double mass_kg) {
    simulation::AircraftState state;
    state.position_ecef_m = kFrame.position_to_ecef({0.0, height_m, 0.0});
    state.ecef_from_body = kFrame.ecef_from_local();
    const auto& aero = type.configuration.aero;
    const double cl = load * mass_kg * 9.81 / (0.5 * density_kg_m3 * speed_m_s * speed_m_s * aero.area_m2);
    const double alpha = (cl - aero.cl_zero) / aero.cl_alpha_per_rad;
    state.velocity_ecef_m_s =
        state.ecef_from_body * (speed_m_s * glm::dvec3(0.0, -std::sin(alpha), -std::cos(alpha)));
    state.throttle = 0.8;
    state.fuel_kg = 1000.0;
    return state;
}

bool sound(const rendering::EffectMesh& mesh) {
    const auto finite = [](const glm::vec4& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
    };
    return mesh.indices.size() % 3 == 0 &&
           std::ranges::all_of(mesh.indices, [&](std::uint32_t i) { return i < mesh.vertices.size(); }) &&
           std::ranges::all_of(mesh.vertices, [&](const rendering::EffectVertex& v) {
               return finite(glm::vec4(v.position_m, 1.0F)) && finite(v.a) && finite(v.b) && finite(v.c) &&
                      finite(v.d);
           });
}

/// By the theorem of Gauss. Positive if the triangles face outwards.
double volume_m3(const rendering::EffectMesh& mesh) {
    double sum = 0.0;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto at = [&](std::size_t k) {
            return glm::dvec3(mesh.vertices[mesh.indices[i + k]].position_m);
        };
        sum += glm::dot(at(0), glm::cross(at(1), at(2))) / 6.0;
    }
    return sum;
}

} // namespace

TEST_CASE("Saturated air holds as much water as the tables say", "[air]") {
    // WMO-No. 8 and the steam tables: 6.11 hPa at 0 C, 23.4 hPa at 20 C, 1.25 hPa at -20 C.
    CHECK(game::saturation_pressure_pa(273.15) == Catch::Approx(611.2));
    CHECK(game::saturation_pressure_pa(293.15) == Catch::Approx(2339.0).epsilon(0.005));
    CHECK(game::saturation_pressure_pa(253.15) == Catch::Approx(125.4).epsilon(0.01));
}

TEST_CASE("Mist forms only below the dew point", "[air]") {
    const MoistAir half{288.15, 101'325.0, 0.5 * game::saturation_pressure_pa(288.15)};
    CHECK(game::condensed_kg_m3(half, 0.0) == 0.0);
    CHECK(game::condensed_kg_m3(half, 0.05) == 0.0);
    CHECK(game::condensed_kg_m3(half, 0.25) > 0.0);
    // Never more than there is: 6.4 g in each cubic metre.
    CHECK(game::condensed_kg_m3(half, 0.5) < 0.0064);
}

TEST_CASE("Jets leave contrails high up and not below", "[air]") {
    const auto at = [](double height_m) { return game::leaves_contrail(game::moist_air(height_m, {})); };
    // In the standard atmosphere the criterion of Schmidt and Appleman is met from about -40 C and colder in
    // most air: between 8 and 11 km.
    CHECK_FALSE(at(0.0));
    CHECK_FALSE(at(5000.0));
    CHECK_FALSE(at(7500.0));
    CHECK(at(11'000.0));
    // Moist air helps.
    const MoistAir dry{223.0, 26'000.0, 0.0};
    MoistAir moist = dry;
    moist.vapour_pa = game::saturation_pressure_pa(moist.temperature_k);
    CHECK_FALSE(game::leaves_contrail({226.0, 26'000.0, 0.0}));
    CHECK(game::leaves_contrail({226.0, 26'000.0, game::saturation_pressure_pa(226.0)}));
    CHECK(game::leaves_contrail(moist));
}

TEST_CASE("Mist over the wings comes with hard turns in moist air", "[air]") {
    const auto f16 = jet("f16c");
    const auto at = [&](double load, CloudCover clouds) {
        const MoistAir air = game::moist_air(500.0, game::cloud_layer(clouds));
        return game::air_show(flying(f16, 500.0, 220.0, 1.167, load, 11'000.0), f16.configuration, air);
    };
    CHECK(at(1.0, CloudCover::kBroken).wing_mist == 0.0);
    CHECK(at(1.0, CloudCover::kBroken).vortex == 0.0);
    CHECK(at(7.0, CloudCover::kScattered).wing_mist > 0.2);
    CHECK(at(7.0, CloudCover::kScattered).vortex > 0.5);
    CHECK(at(7.0, CloudCover::kBroken).wing_mist > at(7.0, CloudCover::kClear).wing_mist);
    // The cores of the vortices show first.
    CHECK(at(4.0, CloudCover::kScattered).vortex > at(4.0, CloudCover::kScattered).wing_mist);
}

TEST_CASE("The cone of mist belongs to the speed of sound", "[air]") {
    const auto f18 = jet("f18c");
    const auto at = [&](double mach, double height_m) {
        const MoistAir air = game::moist_air(height_m, game::cloud_layer(CloudCover::kScattered));
        const double sound_m_s = std::sqrt(1.4 * 287.05 * air.temperature_k);
        const double density = air.pressure_pa / (287.05 * air.temperature_k);
        return game::air_show(flying(f18, height_m, mach * sound_m_s, density, 1.0, 15'000.0),
                              f18.configuration, air)
            .shock_cone;
    };
    CHECK(at(0.85, 300.0) == 0.0);
    CHECK(at(1.0, 300.0) > 0.5);
    CHECK(at(1.0, 11'000.0) < 0.05);                   // There is no water to speak of.
    for (const double mach : {1.13, 1.18, 1.5, 2.0}) { // 757 kt at 12,800 ft is Mach 1.18.
        CHECK(at(mach, 300.0) == 0.0);
        CHECK(at(mach, 3900.0) == 0.0);
    }
}

TEST_CASE("The cone of mist comes and goes", "[air]") {
    const auto f22 = jet("f22a");
    auto state = flying(f22, 300.0, 340.0, 1.19, 1.0, 24'000.0);
    const std::vector<AirEffects::Jet> jets{{1, &state, &f22.configuration, &f22.model}};
    const auto clouds = game::cloud_layer(CloudCover::kScattered);
    AirEffects effects;
    const auto after = [&](double seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) {
            effects.update(1.0 / 60.0, jets, std::nullopt, clouds);
        }
        return effects.show(1).shock_cone;
    };
    const glm::dvec3 at_mach_1 = state.velocity_ecef_m_s;
    CHECK(after(1.5) > 0.5);
    CHECK(after(5.0) < 0.01); // The speed has not changed.
    state.velocity_ecef_m_s = 1.4 * at_mach_1;
    CHECK(after(2.0) == 0.0);
    state.velocity_ecef_m_s = at_mach_1; // Slowing down through it shows it again.
    CHECK(after(1.5) > 0.5);
}

TEST_CASE("The flame follows a nozzle that steers", "[air]") {
    // Direction of the flame's long axis in body axes, and the middle of its box.
    const auto flame = [](const char* id, double elevator) {
        const auto type = jet(id);
        auto state = flying(type, 500.0, 200.0, 1.167, 1.0, 20'000.0);
        state.ecef_from_body = kFrame.ecef_from_local();
        state.throttle = 1.0;
        state.elevator = elevator;
        const std::vector<AirEffects::Jet> jets{{1, &state, &type.configuration, &type.model}};
        AirEffects effects;
        effects.update(5.0, jets, std::nullopt, {});
        const auto mesh = effects.meshes(jets, kFrame).flames;
        REQUIRE(sound(mesh));
        REQUIRE(mesh.vertices.size() >= 8);
        // Corners 0 and 4 differ only along the flame.
        return glm::normalize(glm::dvec3(mesh.vertices[4].position_m - mesh.vertices[0].position_m));
    };
    // 20 degrees at full stick, [2] in docs/reference/F22A.md. Pulling blows the jet up and so pushes the
    // tail down. The margin is that of float at 1 km.
    const double sine = std::sin(20.0 * std::numbers::pi / 180.0);
    CHECK(flame("f22a", 1.0).y == Catch::Approx(sine).margin(1e-3));
    CHECK(flame("f22a", -0.5).y == Catch::Approx(-std::sin(10.0 * std::numbers::pi / 180.0)).margin(1e-3));
    CHECK(flame("f22a", 0.0).z == Catch::Approx(1.0).margin(1e-3));
    CHECK(flame("f15e", 1.0).z == Catch::Approx(1.0).margin(1e-3));
}

TEST_CASE("The afterburner is the last tenth of the throttle", "[air]") {
    const auto f15 = jet("f15e");
    auto state = flying(f15, 500.0, 200.0, 1.167, 1.0, 20'000.0);
    const MoistAir air = game::moist_air(500.0, {});
    state.throttle = 0.9;
    CHECK(game::air_show(state, f15.configuration, air).flame == Catch::Approx(0.0).margin(1e-12));
    state.throttle = 1.0;
    CHECK(game::air_show(state, f15.configuration, air).flame == Catch::Approx(1.0));
    const auto cessna = aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                              "assets/aircraft/c172s/aircraft.cfg");
    REQUIRE(cessna);
    CHECK(game::air_show(state, cessna.value(), air).flame == 0.0);
}

TEST_CASE("A trail stays in the air and fades", "[air]") {
    game::Trail trail(game::kVortexLook);
    const auto at = [](double north_m) { return kFrame.position_to_ecef({0.0, 1000.0, -north_m}); };
    for (int i = 0; i <= 60; ++i) {
        trail.extend(i / 60.0, at(200.0 * i / 60.0), 1.0);
    }
    rendering::EffectMesh mesh;
    trail.draw(1.0, kFrame, mesh);
    REQUIRE(sound(mesh));
    CHECK(volume_m3(mesh) > 0.0);
    float south = -1e9F;
    float north = 1e9F;
    for (const auto& vertex : mesh.vertices) {
        south = std::max(south, vertex.position_m.z);
        north = std::min(north, vertex.position_m.z);
    }
    CHECK(south == Catch::Approx(0.0F).margin(0.01));
    CHECK(north == Catch::Approx(-200.0F).margin(0.01));
    // One place for each 6 to 10 m.
    CHECK(trail.size() > 20);
    CHECK(trail.size() < 36);
    trail.end();
    trail.age(1.0 + game::kVortexLook.life_s + 0.01);
    CHECK(trail.empty());
}

TEST_CASE("A gap and a jump leave a trail open", "[air]") {
    game::Trail trail(game::kSmokeLook);
    const auto at = [](double north_m) { return kFrame.position_to_ecef({0.0, 1000.0, -north_m}); };
    const auto length_m = [&](double now_s) {
        rendering::EffectMesh mesh;
        trail.draw(now_s, kFrame, mesh);
        CHECK(sound(mesh));
        double sum = 0.0;
        for (std::size_t i = 0; i < mesh.vertices.size(); i += 8) {
            sum += glm::distance(glm::dvec3(mesh.vertices[i].a), glm::dvec3(mesh.vertices[i].b));
        }
        return sum;
    };
    for (int i = 0; i <= 300; ++i) {
        trail.extend(i * 0.01, at(i), i <= 100 || i >= 200 ? 1.0 : 0.0);
    }
    // 100 m twice, and the thin ends on both sides of the gap, no longer than two places.
    CHECK(length_m(3.0) == Catch::Approx(200.0).margin(2.0 * 2.0 * game::kSmokeLook.spacing_m));
    const double before_m = length_m(3.0);
    trail.extend(3.01, at(50'000.0), 1.0);
    trail.extend(3.02, at(50'001.0), 1.0);
    CHECK(length_m(3.02) < before_m + 20.0);
}

TEST_CASE("Every jet shows what it does, and what it left outlives it", "[air]") {
    for (const char* const id : {"f16c", "f22a", "f18c", "f35a", "f15e"}) {
        INFO(id);
        const auto type = jet(id);
        REQUIRE(type.model.nozzle);
        REQUIRE(type.model.wing);
        auto state = flying(type, 500.0, 230.0, 1.167, 7.0, 12'000.0);
        state.throttle = 1.0;
        const std::vector<AirEffects::Jet> jets{{3, &state, &type.configuration, &type.model}};
        AirEffects effects;
        const auto clouds = game::cloud_layer(CloudCover::kBroken);
        for (int i = 0; i < 90; ++i) {
            state.position_ecef_m += state.velocity_ecef_m_s / 60.0;
            effects.update(1.0 / 60.0, jets, std::nullopt, clouds);
        }
        const auto meshes = effects.meshes(jets, kFrame);
        for (const auto* mesh : {&meshes.trails, &meshes.flames, &meshes.wing_mist}) {
            CHECK_FALSE(mesh->indices.empty());
            CHECK(sound(*mesh));
            CHECK(volume_m3(*mesh) > 0.0);
        }
        CHECK(meshes.contrails.indices.empty());
        CHECK(effects.show(3).flame > 0.95);
        effects.update(0.1, {}, std::nullopt, clouds);
        CHECK_FALSE(effects.meshes({}, kFrame).trails.indices.empty());
        CHECK(effects.meshes({}, kFrame).flames.indices.empty());
        effects.update(game::kVortexLook.life_s, {}, std::nullopt, clouds);
        CHECK(effects.meshes({}, kFrame).trails.indices.empty());
    }
}

TEST_CASE("Smoke follows a missile and hangs on after it", "[air]") {
    AirEffects effects;
    const auto at = [](double north_m) { return kFrame.position_to_ecef({0.0, 1000.0, -north_m}); };
    for (int i = 0; i <= 60; ++i) {
        effects.update(1.0 / 60.0, {}, at(5.0 * i), {});
    }
    CHECK_FALSE(effects.meshes({}, kFrame).trails.indices.empty());
    CHECK_FALSE(effects.meshes({}, kFrame).flames.indices.empty()); // Its motor.
    effects.update(0.1, {}, std::nullopt, {});
    CHECK_FALSE(effects.meshes({}, kFrame).trails.indices.empty());
    CHECK(effects.meshes({}, kFrame).flames.indices.empty());
    effects.update(0.0, {}, std::nullopt, {}); // While the game is paused nothing fades.
    CHECK_FALSE(effects.meshes({}, kFrame).trails.indices.empty());
    effects.update(game::kSmokeLook.life_s, {}, std::nullopt, {});
    CHECK(effects.meshes({}, kFrame).trails.indices.empty());
}
