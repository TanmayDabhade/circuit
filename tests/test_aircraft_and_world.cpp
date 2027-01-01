#include "aircraft/aircraft_definition.h"
#include "aircraft/model_pose.h"
#include "engine/core/file.h"
#include "engine/core/sha256.h"
#include "world/airfield.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <string>

using namespace circuit;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;

namespace {

std::filesystem::path f16_path() {
    return std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft/f16c/aircraft.cfg";
}

std::string f16_text() {
    const auto bytes = core::read_file(f16_path()).value();
    return {bytes.begin(), bytes.end()};
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

aircraft::AircraftDefinition f16() {
    return aircraft::load_aircraft_definition(f16_path()).value();
}

const aircraft::ControlSurface& surface(const aircraft::AircraftDefinition& definition,
                                        const std::string& node) {
    return *std::ranges::find(definition.model.surfaces, node, &aircraft::ControlSurface::node);
}

/// How far a point one metre behind the hinge's middle moves, in body axes (+X right, +Y up, +Z aft).
glm::dvec3 trailing_edge_motion(const std::string& node, const simulation::AircraftState& state) {
    const auto definition = f16();
    const aircraft::ControlSurface& part = surface(definition, node);
    const glm::dvec3 aft_in_model(1.0, 0.0, 0.0);
    const glm::dvec3 edge = (part.hinge_a + part.hinge_b) / 2.0 + aft_in_model;
    const glm::dvec4 moved = aircraft::surface_rotation(part, state) * glm::dvec4(edge, 1.0);
    return glm::dvec3(aircraft::body_from_model(definition.model) * (moved - glm::dvec4(edge, 1.0)));
}

float area_m2(const core::MeshData& mesh) {
    float area = 0.0F;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const glm::vec3 a = mesh.positions[mesh.indices[i]];
        const glm::vec3 b = mesh.positions[mesh.indices[i + 1]];
        const glm::vec3 c = mesh.positions[mesh.indices[i + 2]];
        const glm::vec3 normal = glm::cross(b - a, c - a);
        CHECK(normal.y > 0.0F); // Counter-clockwise seen from above.
        area += normal.y / 2.0F;
    }
    return area;
}

} // namespace

TEST_CASE("The F-16C definition loads", "[aircraft]") {
    const auto definition = f16();
    CHECK(definition.configuration.id == "f16c");
    CHECK(definition.configuration.empty_mass_kg == 8570.0);
    CHECK(definition.configuration.origin_height_m == 1.6);
    CHECK(definition.model.surfaces.size() == 12);
}

TEST_CASE("Definition mistakes are errors, not defaults", "[aircraft]") {
    const auto message = [](const std::string& text) {
        const auto result = aircraft::parse_aircraft_definition(text, "f16c");
        REQUIRE_FALSE(result);
        return result.error().message;
    };
    const std::string good = f16_text();
    CHECK_THAT(message(replaced(good, "mass.empty_kg = 8570", "")),
               ContainsSubstring("'mass.empty_kg' is missing"));
    CHECK_THAT(message(replaced(good, "8570", "-1")), ContainsSubstring("outside"));
    CHECK_THAT(message(good + "\nmass.empty = 1\n"), ContainsSubstring("unknown key 'mass.empty'"));
    CHECK_THAT(message(replaced(good, "5.79 2.47 0", "6.91 4.79 0")),
               ContainsSubstring("distinct hinge points"));
    CHECK_THAT(message(replaced(good, "0.000000 0.000000 0.796513 0.604621", "0 0 0.92 0.92")),
               ContainsSubstring("'gear.Gear_Nose.stowed_xyzw' is not a rotation"));
}

TEST_CASE("The model is turned to body axes with its origin at the wheels plus the gear height",
          "[aircraft]") {
    const glm::dmat4 body_from_model = aircraft::body_from_model(f16().model);
    const glm::dvec3 nose(body_from_model * glm::dvec4(-6.7, 1.62, 0.0, 1.0)); // Socket_Nose in the asset.
    CHECK_THAT(nose.x, WithinAbs(0.0, 1e-9));
    CHECK_THAT(nose.y, WithinAbs(0.02, 1e-9));
    CHECK_THAT(nose.z, WithinAbs(-6.7, 1e-9));
    const glm::dvec3 left_wing(body_from_model * glm::dvec4(0.0, 1.6, 5.0, 1.0));
    CHECK_THAT(left_wing.x, WithinAbs(-5.0, 1e-9));
}

TEST_CASE("Control surfaces move the right way", "[aircraft]") {
    simulation::AircraftState pull;
    pull.elevator = 1.0;
    CHECK(trailing_edge_motion("Stabilator_L", pull).y > 0.3);
    CHECK(trailing_edge_motion("Stabilator_R", pull).y > 0.3);

    simulation::AircraftState roll_right;
    roll_right.aileron = 1.0;
    CHECK(trailing_edge_motion("Flaperon_L", roll_right).y < -0.3);
    CHECK(trailing_edge_motion("Flaperon_R", roll_right).y > 0.3);
    CHECK(trailing_edge_motion("Stabilator_L", roll_right).y < 0.0);

    simulation::AircraftState right_pedal;
    right_pedal.rudder = 1.0;
    CHECK(trailing_edge_motion("Rudder", right_pedal).x > 0.3);
    CHECK(glm::length(trailing_edge_motion("Rudder", {})) < 1e-12);
}

TEST_CASE("Flaps go down on both wings, at the trailing and the leading edge", "[aircraft]") {
    simulation::AircraftState flaps;
    flaps.trailing_edge_flap_rad = glm::radians(20.0);
    // A point 1 m behind the hinge drops by sin 20 degrees; the hinge's slight sweep and dihedral take under
    // 2%.
    CHECK_THAT(trailing_edge_motion("Flaperon_L", flaps).y, WithinAbs(-0.342, 0.007));
    CHECK_THAT(trailing_edge_motion("Flaperon_R", flaps).y, WithinAbs(-0.342, 0.007));
    CHECK(glm::length(trailing_edge_motion("Leading_Flap_L", flaps)) == 0.0);

    simulation::AircraftState nose_flaps;
    nose_flaps.leading_edge_flap_rad = glm::radians(20.0);
    // This point lies behind the leading-edge hinge, so it rises where the flap itself goes down.
    const glm::dvec3 left = trailing_edge_motion("Leading_Flap_L", nose_flaps);
    const glm::dvec3 right = trailing_edge_motion("Leading_Flap_R", nose_flaps);
    CHECK(left.y > 0.25);
    CHECK_THAT(right.y, WithinAbs(left.y, 1e-3));
}

TEST_CASE("Doors open before the legs move, and every part ends where it should", "[aircraft]") {
    const auto definition = f16();
    REQUIRE(definition.model.gear.size() == 9);
    const auto turned_rad = [](const aircraft::GearPart& part, double extension) {
        simulation::AircraftState state;
        state.gear_extension = extension;
        const glm::dmat4 turn = aircraft::gear_rotation(part, state);
        const glm::dvec4 pivot(part.pivot, 1.0);
        CHECK(glm::length(turn * pivot - pivot) < 1e-12);
        return 2.0 * std::acos(std::min(std::abs(glm::quat_cast(glm::dmat3(turn)).w), 1.0));
    };
    for (const aircraft::GearPart& part : definition.model.gear) {
        CAPTURE(part.node);
        const double stowed_rad = 2.0 * std::acos(std::abs(glm::normalize(part.stowed).w));
        CHECK_THAT(turned_rad(part, 0.0), WithinAbs(stowed_rad, 1e-9));
        CHECK(turned_rad(part, 1.0) < 1e-6); // acos near 1 keeps half the digits.
        if (part.node.starts_with("Door")) {
            CHECK(turned_rad(part, 0.3) < 1e-6);
        } else {
            CHECK_THAT(turned_rad(part, 0.2), WithinAbs(stowed_rad, 1e-9));
            // The leg has moved by less than a fifteenth when the door is open: 0.05 of 0.75.
            CHECK(turned_rad(part, 0.3) > 0.93 * stowed_rad);
        }
    }
}

TEST_CASE("The wheels swing into the fuselage", "[aircraft]") {
    const auto definition = f16();
    const auto part = [&](const std::string& node) {
        return *std::ranges::find(definition.model.gear, node, &aircraft::GearPart::node);
    };
    simulation::AircraftState up;
    up.gear_extension = 0.0;
    // In model axes: nose -x, up +y. The skin is 1.3 m high where the main wheels go and 0.9 m at the nose
    // wheel, measured from f16c_lod0.glb.
    const auto stowed = [&](const std::string& leg, const std::string& wheel) {
        return glm::dvec3(aircraft::gear_rotation(part(leg), up) * glm::dvec4(part(wheel).pivot, 1.0));
    };
    const glm::dvec3 left = stowed("Gear_Main_L", "Wheel_Main_L");
    CHECK(left.x < part("Wheel_Main_L").pivot.x - 0.8); // Forward.
    CHECK(left.y > 1.4);
    CHECK(left.z > 0.3);
    CHECK(left.z < 0.7);
    const glm::dvec3 right = stowed("Gear_Main_R", "Wheel_Main_R");
    CHECK(glm::length(right - left * glm::dvec3(1.0, 1.0, -1.0)) < 1e-6);
    const glm::dvec3 nose = stowed("Gear_Nose", "Wheel_Nose");
    CHECK(nose.x > part("Wheel_Nose").pivot.x + 0.8); // Back.
    CHECK(nose.y > 1.0);
    // Its axle stands upright then, so the wheel lies flat between skin and air duct.
    const glm::dvec3 axle(aircraft::gear_rotation(part("Gear_Nose"), up) *
                          aircraft::gear_rotation(part("Wheel_Nose"), up) * glm::dvec4(0.0, 0.0, 1.0, 0.0));
    CHECK(std::abs(axle.y) > 0.99);
}

TEST_CASE("Runway meshes have the stated dimensions and face up", "[world]") {
    const world::RunwayDefinition runway;
    const world::AirfieldMeshes meshes = world::build_airfield(runway);
    CHECK_THAT(area_m2(meshes.pavement), WithinAbs(3000.0 * 60.0, 1.0));
    CHECK(area_m2(meshes.markings) > 5000.0F);
    for (const glm::vec3& position : meshes.markings.positions) {
        CHECK(std::abs(position.x) <= 22.5F);
        CHECK(std::abs(position.z) <= 1500.0F);
        CHECK(position.y == world::kMarkingLayerM);
    }
}

TEST_CASE("The flat airfield surface is the plane through the runway", "[world]") {
    const simulation::GeodeticPosition centre{0.3, -2.6, 25.0};
    const world::FlatAirfieldSurface surface(centre, {});
    // Half a runway away the plane is about d^2 / 2R = 0.18 m above the ellipsoid-parallel surface.
    for (const glm::dvec3 local :
         {glm::dvec3(0.0), glm::dvec3(20.0, 0.0, -1499.0), glm::dvec3(4000.0, 0.0, 9000.0)}) {
        const auto position = simulation::geodetic_from_ecef(surface.frame().position_to_ecef(local));
        const auto sample = surface.sample(position);
        CHECK_THAT(sample.height_m, WithinAbs(position.height_m, 1e-3));
        const bool on_runway = std::abs(local.x) < 22.5 && std::abs(local.z) < 1500.0;
        CHECK((sample.kind == simulation::SurfaceKind::kRunway) == on_runway);
    }
}

TEST_CASE("The right side of the tail has its own lettering", "[aircraft]") {
    // The original model shows one picture on both sides, which mirrors "SP 412" on the right.
    // tools/fix_f16c_lettering.py adds a second picture; this fails if the original is copied back.
    const auto bytes = core::read_file(f16_path().parent_path() / "f16c_lod0.glb").value();
    const std::string model(bytes.begin(), bytes.end());
    CHECK_THAT(model, ContainsSubstring("\"Tail_BaseColor_Right\""));
    CHECK_THAT(model, ContainsSubstring("USAF markings right\""));
}

TEST_CASE("The aircraft model is the documented one", "[aircraft]") {
    // Its pictures were corrected by tools/fix_f16c_lettering.py. Another export of the model needs that
    // again.
    const auto model = core::read_file(f16_path().parent_path() / "f16c_lod0.glb").value();
    const auto document = core::read_file(CIRCUIT_SOURCE_DIR "/docs/engineering/ASSET_PIPELINE.md").value();
    CHECK_THAT(std::string(document.begin(), document.end()), ContainsSubstring(core::sha256_hex(model)));
}
