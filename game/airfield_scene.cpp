#include "game/airfield_scene.h"

#include "aircraft/model_pose.h"
#include "engine/core/file.h"
#include "engine/core/sha256.h"
#include "game/flight_step.h"

#include <array>
#include <cmath>
#include <filesystem>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <utility>

namespace circuit::game {
namespace {

/// Mid-Pacific, where the reference simulator also centres its world, so ported positions stay comparable.
constexpr simulation::GeodeticPosition kAirfieldPosition{0.0, glm::radians(-150.0), 0.0};
constexpr world::RunwayDefinition kRunway;
constexpr double kGroundExtentM = 20'000.0;
/// Lined up on the centreline past the runway number, facing north.
constexpr glm::dvec3 kParkingLocalM{0.0, 0.0, 1380.0};

constexpr float kSunAzimuthRad = glm::radians(235.0F);
constexpr float kSunElevationRad = glm::radians(38.0F);

glm::vec3 direction_to_sun() {
    const float horizontal = std::cos(kSunElevationRad);
    return {std::sin(kSunAzimuthRad) * horizontal, std::sin(kSunElevationRad),
            -std::cos(kSunAzimuthRad) * horizontal};
}

/// Of the size of the larger airports in assets/world/airfields.txt.
world::AirportLayout taxiways() {
    world::Airfield airfield;
    airfield.length_m = kRunway.length_m;
    airfield.stands = 16;
    return world::airport_layout(airfield);
}

simulation::AircraftState parked(const aircraft::AircraftDefinition& definition,
                                 const world::FlatAirfieldSurface& ground) {
    const auto position = simulation::geodetic_from_ecef(ground.frame().position_to_ecef(kParkingLocalM));
    return simulation::parked_state(definition.configuration, position, 0.0, ground);
}

} // namespace

AirfieldScene::AirfieldScene(rendering::Renderer& renderer, aircraft::AircraftDefinition definition)
    : renderer_(&renderer), definition_(std::move(definition)),
      ground_(kAirfieldPosition, kRunway, taxiways()),
      simulation_(definition_.configuration, parked(definition_, ground_)) {}

core::Result<AirfieldScene> AirfieldScene::load(rendering::Renderer& renderer,
                                                const core::ResourceStore& resources) {
    renderer.set_sun(direction_to_sun());

    const std::array ground_textures = {
        rendering::MaterialTexture{"colorMap", resources.path("assets/textures/ground_color.jpg"), true},
        rendering::MaterialTexture{"normalMap", resources.path("assets/textures/ground_normal.jpg"), false},
    };
    const auto ground = renderer.load_material(resources.path("shaders/ground.filamat"), ground_textures);
    if (!ground) {
        return ground.error();
    }
    const auto pavement = renderer.load_material(resources.path("shaders/pavement.filamat"));
    if (!pavement) {
        return pavement.error();
    }
    const auto paint = renderer.load_material(resources.path("shaders/paint.filamat"));
    if (!paint) {
        return paint.error();
    }
    const world::AirfieldMeshes meshes = world::build_airfield(kRunway, kGroundExtentM);
    const core::MeshData taxiway_mesh = world::taxiway_mesh(taxiways(), kRunway.shoulder_width_m);
    for (const auto& [mesh, material] :
         {std::pair{&meshes.ground, ground.value()}, std::pair{&meshes.pavement, pavement.value()},
          std::pair{&taxiway_mesh, pavement.value()}, std::pair{&meshes.markings, paint.value()}}) {
        if (const auto added = renderer.add_ground_mesh(*mesh, material); !added) {
            return added.error();
        }
    }

    const std::filesystem::path aircraft_file = resources.path("assets/aircraft/f16c/aircraft.cfg");
    auto definition = aircraft::load_aircraft_definition(aircraft_file);
    if (!definition) {
        return definition.error();
    }
    const auto aircraft_bytes = core::read_file(aircraft_file);
    if (!aircraft_bytes) {
        return aircraft_bytes.error();
    }
    AirfieldScene scene(renderer, std::move(definition).value());
    scene.aircraft_sha256_ = core::sha256_hex(aircraft_bytes.value());
    const auto model = renderer.load_model(aircraft_file.parent_path() / scene.definition_.model.file);
    if (!model) {
        return model.error();
    }
    scene.model_ = model.value();
    for (const aircraft::ControlSurface& surface : scene.definition_.model.surfaces) {
        const auto node = renderer.find_node(scene.model_, surface.node);
        if (!node) {
            return node.error();
        }
        scene.surfaces_.push_back({surface, node.value()});
    }
    scene.present(1.0);
    return scene;
}

void AirfieldScene::step(const simulation::AircraftControls& controls) {
    step_in_standard_air(simulation_, controls, ground_);
}

void AirfieldScene::present(double fraction) {
    const simulation::AircraftState state = simulation::interpolated(simulation_.snapshot(), fraction);
    const simulation::LocalFrame& frame = ground_.frame();
    pose_ = {frame.position_to_local(state.position_ecef_m), frame.local_from_ecef() * state.ecef_from_body,
             frame.vector_to_local(state.velocity_ecef_m_s)};
    const glm::dmat4 render_from_body =
        glm::translate(glm::dmat4(1.0), pose_.position_m) * glm::mat4_cast(pose_.render_from_body);
    renderer_->set_model_transform(model_, render_from_body * aircraft::body_from_model(definition_.model));
    for (const MovingSurface& surface : surfaces_) {
        renderer_->set_node_motion(surface.node, aircraft::surface_rotation(surface.definition, state));
    }
}

} // namespace circuit::game
