#include "game/airfield_scene.h"
#include "game/starting_airfield.h"
#include "game/warnings.h"

#include "aircraft/model_pose.h"
#include "engine/core/file.h"
#include "engine/core/sha256.h"
#include "world/sun_position.h"

#include <array>
#include <cmath>
#include <filesystem>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <utility>

namespace circuit::game {
namespace {

/// Mid-Pacific, where the reference simulator also centres its world, so ported positions stay comparable.
constexpr simulation::GeodeticPosition kAirfieldPosition{0.0, glm::radians(-150.0), 0.0};
constexpr world::RunwayDefinition kRunway;
constexpr double kGroundExtentM = 20'000.0;

/// Clocks at the airfield, 150 degrees west, are ten hours behind UTC. The date is fixed.
constexpr std::chrono::hours kUtcOffset{-10};
constexpr std::chrono::sys_days kDate{std::chrono::December / 21 / 2026};

glm::vec3 direction_to_sun(const simulation::LocalFrame& frame, std::chrono::minutes local_time) {
    return frame.vector_to_local(world::ecef_direction_to_sun(kDate + local_time - kUtcOffset));
}

} // namespace

AirfieldScene::AirfieldScene(rendering::Renderer& renderer, aircraft::AircraftDefinition definition,
                             const world::FlatAirfieldSurface& ground, const FlightStart& start,
                             Flight flight)
    : renderer_(&renderer), definition_(std::move(definition)), ground_(ground), flight_(std::move(flight)),
      guide_(definition_.configuration, kRunway.length_m, 0.0), tower_(starting_airfield()),
      levers_(start.levers) {}

core::Result<AirfieldScene> AirfieldScene::load(rendering::Renderer& renderer,
                                                const core::ResourceStore& resources, StartPlace place,
                                                std::chrono::minutes local_time) {
    const world::FlatAirfieldSurface surface(kAirfieldPosition, kRunway,
                                             world::airport_layout(starting_airfield()));
    renderer.set_sun(direction_to_sun(surface.frame(), local_time));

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
    const core::MeshData taxiway_mesh =
        world::taxiway_mesh(world::airport_layout(starting_airfield()), kRunway.shoulder_width_m);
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
    const auto start = flight_start(place, definition.value().configuration, surface.frame(), surface);
    if (!start) {
        return start.error();
    }
    auto flight = Flight::create(definition.value().configuration, start.value(), surface.frame());
    if (!flight) {
        return flight.error();
    }
    AirfieldScene scene(renderer, std::move(definition).value(), surface, start.value(),
                        std::move(flight).value());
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
    for (const aircraft::GearPart& part : scene.definition_.model.gear) {
        const auto node = renderer.find_node(scene.model_, part.node);
        if (!node) {
            return node.error();
        }
        scene.gear_.push_back({part, node.value()});
    }
    scene.present(1.0);
    return scene;
}

void AirfieldScene::step(const simulation::AircraftControls& controls) {
    flight_.step(controls, ground_);
    const simulation::AircraftState& state = flight_.simulation().state();
    const TowerTraffic pilot = pilot_as_traffic();
    guide_.update({pilot.position_m, pilot.height_m, glm::length(state.velocity_ecef_m_s),
                   state.gear_extension, state.on_ground});
    tower_.observe(pilot);
}

TowerTraffic AirfieldScene::pilot_as_traffic() const {
    const simulation::AircraftState& state = flight_.simulation().state();
    const glm::dvec3 local_m = ground_.frame().position_to_local(state.position_ecef_m);
    const glm::dvec3 nose =
        ground_.frame().vector_to_local(state.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
    return {{local_m.x, -local_m.z},
            std::atan2(nose.x, -nose.z),
            local_m.y - definition_.configuration.origin_height_m,
            state.on_ground};
}

std::string AirfieldScene::call_tower() {
    return tower_.call(pilot_as_traffic(), {}).text; // Nobody else flies yet.
}

std::string AirfieldScene::advice() const {
    if (const auto urgent = warning(situation(flight_.simulation(), ground_, flight_.has_flown()))) {
        return std::string(describe(*urgent));
    }
    const TowerTraffic pilot = pilot_as_traffic();
    const bool off_runway = std::abs(pilot.position_m.x) > kRunway.width_m / 2.0;
    if (pilot.on_ground &&
        (off_runway || !tower_.route().points.empty() || guide_.leg() == CircuitGuide::Leg::kDone)) {
        return tower_.taxi_prompt(pilot);
    }
    return guide_.prompt();
}

void AirfieldScene::restart() {
    flight_.restart();
    guide_ = CircuitGuide(definition_.configuration, kRunway.length_m, 0.0);
    tower_ = Tower(starting_airfield());
    present(1.0);
}

void AirfieldScene::present(double fraction) {
    const simulation::AircraftState state =
        simulation::interpolated(flight_.simulation().snapshot(), fraction);
    displayed_ = state;
    const simulation::LocalFrame& frame = ground_.frame();
    pose_ = {frame.position_to_local(state.position_ecef_m), frame.local_from_ecef() * state.ecef_from_body,
             frame.vector_to_local(state.velocity_ecef_m_s)};
    const glm::dmat4 render_from_body =
        glm::translate(glm::dmat4(1.0), pose_.position_m) * glm::mat4_cast(pose_.render_from_body);
    renderer_->set_model_transform(model_, render_from_body * aircraft::body_from_model(definition_.model));
    for (const MovingSurface& surface : surfaces_) {
        renderer_->set_node_motion(surface.node, aircraft::surface_rotation(surface.definition, state));
    }
    for (const MovingGear& part : gear_) {
        renderer_->set_node_motion(part.node, aircraft::gear_rotation(part.definition, state));
    }
}

} // namespace circuit::game
