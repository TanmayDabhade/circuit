#include "aircraft/aircraft_definition.h"
#include "aircraft/model_pose.h"
#include "engine/core/file.h"
#include "world/airfield.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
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
    CHECK(definition.model.surfaces.size() == 5);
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

TEST_CASE("Runway meshes have the stated dimensions and face up", "[world]") {
    const world::RunwayDefinition runway;
    const world::AirfieldMeshes meshes = world::build_airfield(runway, 20000.0);
    CHECK_THAT(area_m2(meshes.pavement), WithinAbs(3000.0 * 60.0, 1.0));
    CHECK_THAT(area_m2(meshes.ground), WithinAbs(1.6e9, 1e3));
    CHECK(area_m2(meshes.markings) > 5000.0F);
    for (const glm::vec3& position : meshes.markings.positions) {
        CHECK(std::abs(position.x) <= 22.5F);
        CHECK(std::abs(position.z) <= 1500.0F);
        CHECK(position.y == world::kMarkingLayerM);
    }
}

TEST_CASE("The airfield surface is the plane the meshes are drawn on", "[world]") {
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
    // tools/fix_f16c_tail_lettering.py adds a second picture; this fails if the original is copied back.
    const auto bytes = core::read_file(f16_path().parent_path() / "f16c_lod0.glb").value();
    const std::string model(bytes.begin(), bytes.end());
    CHECK_THAT(model, ContainsSubstring("\"Tail_BaseColor_Right\""));
    CHECK_THAT(model, ContainsSubstring("USAF markings right\""));
}
