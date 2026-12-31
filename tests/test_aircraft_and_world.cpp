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
    CHECK(definition.model.surfaces.size() == 7);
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
    CHECK_THAT(message(replaced(good, "0 0 0.924274 0.381729", "0 0 0.92 0.92")),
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

TEST_CASE("Gear parts reach the poses of the reference at both ends", "[aircraft]") {
    // docs/reference/F16C_MODEL.md, x y z w, transcribed from the Rust simulator. R1 allows 0.1 degrees.
    const std::map<std::string, glm::dquat> reference = {
        {"Gear_Nose", {0.38173, 0.0, 0.0, 0.92427}},
        {"Gear_Main_L", {0.79182, -0.16966, 0.26936, 0.52123}},
        {"Gear_Main_R", {0.79182, 0.16966, -0.26936, 0.52123}},
        {"Wheel_Main_L", {0.67987, -0.43994, 0.17810, -0.55903}},
        {"Wheel_Main_R", {0.67987, 0.43994, -0.17810, -0.55903}},
        {"Door_Nose", glm::angleAxis(glm::radians(-90.0), glm::dvec3(1.0, 0.0, 0.0))},
        {"Door_Main_L", glm::angleAxis(glm::radians(90.0), glm::dvec3(1.0, 0.0, 0.0))},
        {"Door_Main_R", glm::angleAxis(glm::radians(-90.0), glm::dvec3(1.0, 0.0, 0.0))},
    };
    const auto definition = f16();
    REQUIRE(definition.model.gear.size() == reference.size());
    for (const aircraft::GearPart& part : definition.model.gear) {
        CAPTURE(part.node);
        simulation::AircraftState state;
        state.gear_extension = 1.0;
        const glm::dmat4 down = aircraft::gear_rotation(part, state);
        CHECK(glm::length(down * glm::dvec4(1.0, 2.0, 3.0, 1.0) - glm::dvec4(1.0, 2.0, 3.0, 1.0)) < 1e-12);

        state.gear_extension = 0.0;
        const glm::dmat4 up = aircraft::gear_rotation(part, state);
        const glm::dquat error =
            glm::quat_cast(glm::dmat3(up)) * glm::conjugate(glm::normalize(reference.at(part.node)));
        CHECK(2.0 * std::acos(std::min(std::abs(error.w), 1.0)) < glm::radians(0.1));
        const glm::dvec4 pivot(part.pivot, 1.0);
        CHECK(glm::length(up * pivot - pivot) < 1e-12);
    }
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
