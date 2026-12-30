#include "game/airfield_scene.h"
#include "game/starting_airfield.h"
#include "game/warnings.h"

#include "aircraft/model_pose.h"
#include "engine/core/file.h"
#include "engine/core/sha256.h"
#include "world/sun_position.h"

#include <cmath>
#include <filesystem>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <utility>

namespace circuit::game {
namespace {

/// Clocks at the airfield, near 150 degrees west, are ten hours behind UTC. The date is fixed.
constexpr std::chrono::hours kUtcOffset{-10};
constexpr std::chrono::sys_days kDate{std::chrono::December / 21 / 2026};

glm::vec3 direction_to_sun(const simulation::LocalFrame& frame, std::chrono::minutes local_time) {
    return frame.vector_to_local(world::ecef_direction_to_sun(kDate + local_time - kUtcOffset));
}

world::FieldFrame field_frame(const world::Airfield& airfield) {
    return {world::geodetic_from_map(airfield.centre_km, airfield.elevation_m), airfield.heading_rad};
}

} // namespace

AirfieldScene::AirfieldScene(rendering::Renderer& renderer, aircraft::AircraftDefinition definition,
                             std::unique_ptr<const world::TerrainFunction> terrain, Landscape landscape,
                             const FlightStart& start, Flight flight)
    : renderer_(&renderer), definition_(std::move(definition)), terrain_(std::move(terrain)),
      ground_(*terrain_), landscape_(std::move(landscape)), airfield_(starting_airfield()),
      field_(field_frame(airfield_)), anchor_(start.state.position_ecef_m), flight_(std::move(flight)),
      guide_(definition_.configuration, airfield_.length_m, airfield_.heading_rad), tower_(airfield_),
      levers_(start.levers) {}

core::Result<AirfieldScene> AirfieldScene::load(rendering::Renderer& renderer,
                                                const core::ResourceStore& resources, StartPlace place,
                                                std::chrono::minutes local_time) {
    auto loaded_terrain = world::TerrainFunction::load(resources.path("assets/world"));
    if (!loaded_terrain) {
        return loaded_terrain.error();
    }
    auto terrain = std::make_unique<const world::TerrainFunction>(std::move(loaded_terrain).value());
    const world::Airfield airfield = starting_airfield();
    const world::FieldFrame field = field_frame(airfield);
    const simulation::GeodeticPosition middle =
        world::geodetic_from_map(airfield.centre_km, airfield.elevation_m);
    renderer.set_sun(direction_to_sun(simulation::LocalFrame(middle), local_time));
    auto landscape = Landscape::load(renderer, resources, *terrain);
    if (!landscape) {
        return landscape.error();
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
    const auto start =
        flight_start(place, definition.value().configuration, field, world::TerrainSurface(*terrain));
    if (!start) {
        return start.error();
    }
    auto flight = Flight::create(definition.value().configuration, start.value(), field);
    if (!flight) {
        return flight.error();
    }
    AirfieldScene scene(renderer, std::move(definition).value(), std::move(terrain),
                        std::move(landscape).value(), start.value(), std::move(flight).value());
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
    scene.landscape_.place(scene.anchor_.frame());
    scene.present(1.0);
    if (const auto updated = scene.update_landscape(Landscape::Wait::kForAllTiles); !updated) {
        return updated.error();
    }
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
    const glm::dvec3 local_m = field_.position_to_local(state.position_ecef_m);
    const glm::dvec3 nose = field_.vector_to_local(state.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
    // Not local_m.y: 10 km away, the ground has dropped 8 m below the plane of the field.
    const double altitude_m = simulation::geodetic_from_ecef(state.position_ecef_m).height_m;
    return {{local_m.x, -local_m.z},
            std::atan2(nose.x, -nose.z),
            altitude_m - airfield_.elevation_m - definition_.configuration.origin_height_m,
            state.on_ground};
}

std::string AirfieldScene::call_tower() {
    return tower_.call(pilot_as_traffic(), {}).text; // Nobody else flies yet.
}

AirfieldScene::Advice AirfieldScene::advice() const {
    if (const auto urgent = warning(situation(flight_.simulation(), ground_, flight_.has_flown()))) {
        return {std::string(describe(*urgent)), true};
    }
    const TowerTraffic pilot = pilot_as_traffic();
    const bool off_runway = std::abs(pilot.position_m.x) > airfield_.runway_width_m() / 2.0;
    if (pilot.on_ground &&
        (off_runway || !tower_.route().points.empty() || guide_.leg() == CircuitGuide::Leg::kDone)) {
        return {tower_.taxi_prompt(pilot)};
    }
    return {guide_.prompt()};
}

core::Result<void> AirfieldScene::begin(StartPlace place, std::chrono::minutes local_time) {
    const auto start = flight_start(place, definition_.configuration, field_, ground_);
    if (!start) {
        return start.error();
    }
    auto flight = Flight::create(definition_.configuration, start.value(), field_);
    if (!flight) {
        return flight.error();
    }
    flight_ = std::move(flight).value();
    levers_ = start.value().levers;
    renderer_->set_sun(direction_to_sun(
        simulation::LocalFrame(world::geodetic_from_map(airfield_.centre_km, airfield_.elevation_m)),
        local_time));
    restart();
    return update_landscape(Landscape::Wait::kForAllTiles);
}

void AirfieldScene::restart() {
    flight_.restart();
    guide_ = CircuitGuide(definition_.configuration, airfield_.length_m, airfield_.heading_rad);
    tower_ = Tower(airfield_);
    present(1.0);
}

core::Result<void> AirfieldScene::update_landscape(Landscape::Wait wait) {
    return landscape_.update(anchor_.frame().position_to_ecef(pose_.position_m), wait);
}

double AirfieldScene::ground_height_m(const glm::dvec3& render_position_m) const {
    simulation::GeodeticPosition foot =
        simulation::geodetic_from_ecef(anchor_.frame().position_to_ecef(render_position_m));
    foot.height_m = ground_.sample(foot).height_m;
    return anchor_.frame().position_to_local(simulation::ecef_from_geodetic(foot)).y;
}

std::optional<glm::dmat4> AirfieldScene::present(double fraction) {
    const simulation::AircraftState state =
        simulation::interpolated(flight_.simulation().snapshot(), fraction);
    displayed_ = state;
    const auto moved = anchor_.follow(state.position_ecef_m);
    if (moved) {
        landscape_.place(anchor_.frame());
    }
    const simulation::LocalFrame& frame = anchor_.frame();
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
    return moved;
}

} // namespace circuit::game
