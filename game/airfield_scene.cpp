#include "game/airfield_scene.h"
#include "game/store_meshes.h"
#include "game/warnings.h"

#include "aircraft/model_pose.h"
#include "engine/core/file.h"
#include "engine/core/log.h"
#include "engine/core/sha256.h"
#include "simulation/propulsion.h"
#include "world/carrier_mesh.h"
#include "world/escorts.h"
#include "world/sun_position.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <tuple>
#include <utility>

namespace circuit::game {
namespace {

/// Clocks at the airfield, near 150 degrees west, are ten hours behind UTC. The date is fixed.
constexpr std::chrono::hours kUtcOffset{-10};
constexpr std::chrono::sys_days kDate{std::chrono::December / 21 / 2026};

glm::vec3 direction_to_sun(const simulation::LocalFrame& frame, std::chrono::minutes local_time) {
    return frame.vector_to_local(world::ecef_direction_to_sun(kDate + local_time - kUtcOffset));
}

} // namespace

AirfieldScene::AirfieldScene(rendering::Renderer& renderer, aircraft::AircraftDefinition definition,
                             std::unique_ptr<const world::TerrainFunction> terrain, Landscape landscape,
                             const world::Airfield& airport, const FlightStart& start, Flight flight)
    : renderer_(&renderer), definition_(std::move(definition)), terrain_(std::move(terrain)),
      ground_(world::TerrainSurface(*terrain_), track_.pose(0.0)), shown_ship_(ground_.carrier()),
      landscape_(std::move(landscape)), anchor_(start.state.position_ecef_m), flight_(std::move(flight)),
      navigator_(*terrain_, definition_.configuration, airport), levers_(start.levers) {}

core::Result<AirfieldScene> AirfieldScene::load(rendering::Renderer& renderer,
                                                const core::ResourceStore& resources, const FlightPlan& plan,
                                                const Progress& progress) {
    progress("the sky");
    auto loaded_terrain = world::TerrainFunction::load(resources.path("assets/world"));
    if (!loaded_terrain) {
        return loaded_terrain.error();
    }
    auto terrain = std::make_unique<const world::TerrainFunction>(std::move(loaded_terrain).value());
    const world::FieldFrame field = field_frame(plan.airport);
    const simulation::GeodeticPosition middle =
        world::geodetic_from_map(plan.airport.centre_km, plan.airport.elevation_m);
    renderer.set_sun(direction_to_sun(simulation::LocalFrame(middle), plan.local_time));
    if (const auto clouds = renderer.set_clouds(cloud_layer(plan.clouds), resources.path("shaders"));
        !clouds) {
        return clouds.error();
    }
    progress("the airports");
    auto landscape = Landscape::load(renderer, resources, *terrain);
    if (!landscape) {
        return landscape.error();
    }

    const std::filesystem::path aircraft_file =
        resources.path("assets/aircraft/" + plan.aircraft_id + "/aircraft.cfg");
    auto definition = aircraft::load_aircraft_definition(aircraft_file);
    if (!definition) {
        return definition.error();
    }
    const auto clean = definition.value().configuration;
    definition.value().configuration =
        aircraft::with_loadout(std::move(definition.value().configuration), plan.loadout);
    const auto aircraft_bytes = core::read_file(aircraft_file);
    if (!aircraft_bytes) {
        return aircraft_bytes.error();
    }
    const auto ship_steps = static_cast<std::uint64_t>(plan.ship_time_s * simulation::kStepsPerSecond);
    const world::CarrierPose ship =
        world::CarrierTrack::off_sterling().pose(static_cast<double>(ship_steps) * simulation::kStepSeconds);
    auto start = flight_start(plan.start, definition.value().configuration, plan.airport, field,
                              world::CarrierSurface(world::TerrainSurface(*terrain), ship), &ship, plan.slot);
    if (!start) {
        return start.error();
    }
    // Runways are used against the wind, but it seldom blows right along them: half of it comes from the
    // side.
    constexpr double kOffRunwayRad = std::numbers::pi / 6.0;
    constexpr double kRoughInRainM_s = 1.5; // Light to moderate. Estimated.
    const Wind wind(plan.wind, plan.airport.heading_rad + kOffRunwayRad,
                    plan.clouds == CloudCover::kRain && plan.wind != WindStrength::kCalm ? kRoughInRainM_s
                                                                                         : 0.0);
    if (!start.value().state.on_ground) { // It flies in this air already.
        const simulation::GeodeticPosition at =
            simulation::geodetic_from_ecef(start.value().state.position_ecef_m);
        start.value().state.velocity_ecef_m_s +=
            simulation::LocalFrame(at).vector_to_ecef(wind.mean_m_s(at.height_m - plan.airport.elevation_m));
    }
    auto flight = Flight::create(definition.value().configuration, start.value(), field);
    if (!flight) {
        return flight.error();
    }
    AirfieldScene scene(renderer, std::move(definition).value(), std::move(terrain),
                        std::move(landscape).value(), plan.airport, start.value(), std::move(flight).value());
    scene.clean_ = clean;
    scene.ship_steps_ = scene.first_ship_steps_ = ship_steps;
    scene.start_place_ = plan.start;
    scene.slot_ = plan.slot;
    scene.wind_ = wind;
    scene.cloud_base_m_ = cloud_layer(plan.clouds).base_m;
    scene.navigator_.set_wind(wind);
    scene.ground_.move_to(ship);
    scene.shown_ship_ = ship;
    scene.aircraft_sha256_ = core::sha256_hex(aircraft_bytes.value());
    progress("the aircraft");
    if (const auto loaded = scene.load_models(aircraft_file.parent_path()); !loaded) {
        return loaded.error();
    }
    if (const auto loaded = scene.load_stores(resources, plan.loadout); !loaded) {
        return loaded.error();
    }
    if (const auto loaded = scene.load_ships(resources); !loaded) {
        return loaded.error();
    }
    scene.landscape_.place(scene.anchor_.frame());
    scene.present(1.0);
    progress("the ground");
    if (const auto updated = scene.update_landscape(Landscape::Wait::kForAllTiles); !updated) {
        return updated.error();
    }
    return scene;
}

core::Result<void> AirfieldScene::load_models(const std::filesystem::path& folder) {
    const auto files = detail_files(folder / definition_.model.file);
    opponent_file_ = files.back();
    for (const std::filesystem::path& file : files) {
        const auto id = renderer_->load_model(file);
        if (!id) {
            return id.error();
        }
        Model model{id.value(), {}, {}, {}};
        for (const aircraft::ControlSurface& surface : definition_.model.surfaces) {
            const auto node = renderer_->find_node(model.id, surface.node);
            if (!node) {
                return node.error();
            }
            model.surfaces.push_back(node.value());
        }
        for (const aircraft::GearPart& part : definition_.model.gear) {
            const auto node = renderer_->find_node(model.id, part.node);
            if (!node) {
                return node.error();
            }
            model.gear.push_back(node.value());
        }
        for (const aircraft::BayPart& part : definition_.model.bays) {
            const auto node = renderer_->find_node(model.id, part.node);
            if (!node) {
                return node.error();
            }
            model.bays.push_back(node.value());
        }
        renderer_->set_model_visible(model.id, models_.empty());
        models_.push_back(std::move(model));
    }
    detail_ = DetailLevel(models_.size());
    return {};
}

core::Result<void> AirfieldScene::load_stores(const core::ResourceStore& resources,
                                              const aircraft::Loadout& loadout) {
    initial_stores_ = loadout;
    loadout_ = loadout;
    const core::MeshData mesh = store_mesh(loadout);
    if (mesh.indices.empty()) {
        return {};
    }
    const auto material = renderer_->load_material(resources.path("shaders/cockpit.filamat"));
    if (!material) {
        return material.error();
    }
    const auto added = renderer_->add_ground_mesh(mesh, material.value(), true);
    if (!added) {
        return added.error();
    }
    paint_ = material.value();
    stores_ = added.value();
    return {};
}

core::Result<void> AirfieldScene::load_ships(const core::ResourceStore& resources) {
    const auto load =
        [&](const core::MeshData& hull, const core::MeshData& wake,
            const core::MeshData& lights) -> core::Result<std::vector<rendering::GroundMeshId>> {
        std::vector<rendering::GroundMeshId> meshes;
        for (const auto& [mesh, material_file, shadows] :
             {std::tuple{&hull, "shaders/painted.filamat", true},
              std::tuple{&wake, "shaders/foam.filamat", false},
              std::tuple{&lights, "shaders/light.filamat", false}}) {
            const auto material = renderer_->load_material(resources.path(material_file));
            if (!material) {
                return material.error();
            }
            const auto added = renderer_->add_ground_mesh(*mesh, material.value(), shadows);
            if (!added) {
                return added.error();
            }
            meshes.push_back(added.value());
        }
        return meshes;
    };
    auto carrier = load(world::carrier_mesh(), world::carrier_wake(), world::carrier_lights());
    if (!carrier) {
        return carrier.error();
    }
    ship_meshes_ = std::move(carrier.value());
    for (const world::Escort& escort : world::escorts()) {
        auto meshes = load(world::escort_mesh(escort), world::escort_wake(escort.kind),
                           world::escort_lights(escort.kind));
        if (!meshes) {
            return meshes.error();
        }
        escort_meshes_.push_back(std::move(meshes.value()));
    }
    return {};
}

void AirfieldScene::place_ships(double fraction) {
    // As the aircraft: between the last two steps. Nothing moves before the first and after a crash.
    const double steps = ship_steps_ == first_ship_steps_ || flight_.crash()
                             ? static_cast<double>(ship_steps_)
                             : static_cast<double>(ship_steps_) - 1.0 + fraction;
    shown_ship_ = track_.pose(steps * simulation::kStepSeconds);
    place_ship(ship_meshes_, shown_ship_.ship);
    for (std::size_t i = 0; i < escort_meshes_.size(); ++i) {
        place_ship(escort_meshes_[i], world::escort_frame(shown_ship_, world::escorts()[i]));
    }
}

void AirfieldScene::place_ship(const std::vector<rendering::GroundMeshId>& meshes,
                               const world::FieldFrame& ship) {
    const simulation::LocalFrame& frame = anchor_.frame();
    const auto axis = [&](const glm::dvec3& of_ship) {
        return glm::dvec4(frame.vector_to_local(ship.vector_to_ecef(of_ship)), 0.0);
    };
    const glm::dmat4 render_from_ship(
        axis({1.0, 0.0, 0.0}), axis({0.0, 1.0, 0.0}), axis({0.0, 0.0, 1.0}),
        glm::dvec4(frame.position_to_local(ship.position_to_ecef(glm::dvec3(0.0))), 1.0));
    for (const rendering::GroundMeshId mesh : meshes) {
        renderer_->set_ground_transform(mesh, render_from_ship);
    }
}

bool AirfieldScene::on_carrier() const {
    const simulation::AircraftState& state = flight_.simulation().state();
    return state.on_ground && ground_.sample(simulation::geodetic_from_ecef(state.position_ecef_m)).kind ==
                                  simulation::SurfaceKind::kDeck;
}

bool AirfieldScene::approaching_carrier() const {
    return definition_.configuration.hook && displayed_.hook > 0.0 && near_carrier();
}

bool AirfieldScene::near_carrier() const {
    const auto away_m = [&](const world::FieldFrame& from) {
        return glm::length(from.position_to_local(displayed_.position_ecef_m));
    };
    return !displayed_.on_ground && away_m(shown_ship_.ship) < away_m(navigator_.field());
}

void AirfieldScene::refresh_stores() {
    definition_.configuration = aircraft::with_loadout(clean_, loadout_);
    flight_.update_stores(definition_.configuration);
    navigator_.update_aircraft(definition_.configuration);
    if (stores_) {
        renderer_->remove_ground_mesh(*stores_);
        stores_.reset();
    }
    const auto mesh = store_mesh(loadout_);
    if (!mesh.indices.empty()) {
        const auto added = renderer_->add_ground_mesh(mesh, paint_, true);
        if (added)
            stores_ = added.value();
        else
            core::log_warning("Stores: {}", added.error().message);
    }
}
void AirfieldScene::step(const simulation::AircraftControls& controls, CombatInput input) {
    if (!flight_.crash()) {
        // The ship where it is at the start of the step, as the aircraft is.
        ground_.move_to(track_.pose(static_cast<double>(ship_steps_) * simulation::kStepSeconds));
        ++ship_steps_;
    }
    const world::FieldFrame deck = ground_.carrier().landing_area();
    const simulation::AircraftState& state = flight_.simulation().state();
    const simulation::GeodeticPosition at = simulation::geodetic_from_ecef(state.position_ecef_m);
    const double below_m = std::max(ground_.sample(at).height_m, 0.0);
    wind_ecef_m_s_ = simulation::LocalFrame(at).vector_to_ecef(
        wind_.step(at.height_m - below_m, glm::length(state.velocity_ecef_m_s - wind_ecef_m_s_)));
    flight_.step(controls, ground_, &deck, wind_ecef_m_s_);
    const glm::dvec3 drift_m = wind_.mean_m_s(cloud_base_m_) * simulation::kStepSeconds;
    cloud_origin_m_ -= glm::dvec2(drift_m.x, drift_m.z);
    if (state.catapult == simulation::CatapultPhase::kStroke) {
        launched_ = true;
    } else if (launched_ && state.on_ground && !on_carrier() &&
               glm::length(deck.position_to_local(state.position_ecef_m)) > world::carrier::kLengthM) {
        launched_ = false; // Back on land.
    }
    if (flight_.crash())
        combat_ = {};
    else if (input.arm || combat_.armed()) {
        const bool flying = combat_.flying();
        combat_.step(input, state, loadout_, bay_opening_ >= 1.0 && bays_open_, ground_);
        if (combat_.target_visible() && !combat_.ground_target() && !opponent_) {
            const auto model = renderer_->load_model(opponent_file_);
            if (model) {
                opponent_ = model.value();
                renderer_->set_model_visible(*opponent_, false);
            } else {
                combat_ = {};
                core::log_warning("Target aircraft: {}", model.error().message);
            }
        }
        if (combat_.ground_target() && combat_.target_visible() && !range_marker_) {
            const auto added = renderer_->add_ground_mesh(range_marker_mesh(), paint_, false);
            if (added) {
                range_marker_ = added.value();
            } else {
                combat_ = {};
                core::log_warning("Range marker: {}", added.error().message);
            }
        }
        if (combat_.needs_bay(loadout_))
            bays_open_ = true;
        if (!flying && combat_.flying()) {
            refresh_stores();
            const auto added =
                renderer_->add_ground_mesh(missile_mesh(*loadout_.at(combat_.station()).type), paint_, false);
            if (added)
                missile_ = added.value();
            else
                core::log_warning("Missile: {}", added.error().message);
        }
    }
    if (missile_ && !combat_.flying()) {
        renderer_->remove_ground_mesh(*missile_);
        missile_.reset();
    }
    if (!flight_.crash()) {
        navigator_.update(state);
    }
    flight_.set_runway(navigator_.field());
}

TowerReply AirfieldScene::call_tower(std::span<const simulation::AircraftState> others) {
    return navigator_.call_tower(flight_.simulation().state(), others);
}

void AirfieldScene::set_ship_time(double seconds) {
    constexpr double kMayDifferS = 0.5; // 8 m.
    constexpr double kNearM = 8'000.0;
    shared_ship_ = true;
    const double now_s = static_cast<double>(ship_steps_) * simulation::kStepSeconds;
    if (std::abs(seconds - now_s) > kMayDifferS && seconds >= 0.0 &&
        glm::distance(displayed_.position_ecef_m, shown_ship_.ship.position_to_ecef(glm::dvec3(0.0))) >
            kNearM) {
        ship_steps_ = static_cast<std::uint64_t>(seconds * simulation::kStepsPerSecond);
    }
}

bool AirfieldScene::pull_up() const {
    return warning(situation(flight_.simulation(), ground_, flight_.has_flown(), wind_ecef_m_s_)) ==
           Warning::kPullUp;
}

AirfieldScene::Advice AirfieldScene::advice() const {
    if (const auto urgent =
            warning(situation(flight_.simulation(), ground_, flight_.has_flown(), wind_ecef_m_s_))) {
        return {std::string(describe(*urgent)), true};
    }
    if (combat_.armed())
        return {combat_.status(loadout_, bay_opening_ >= 1.0 && bays_open_)};
    if (launched_ && !flight_.crash()) {
        // Also on the last metres between the shuttle and the edge of the deck.
        constexpr double kRollingM_s = 30.0;
        const simulation::AircraftState& state = flight_.simulation().state();
        const double over_deck_m_s =
            glm::length(state.velocity_ecef_m_s - ground_.carrier().velocity_ecef_m_s);
        if (state.catapult == simulation::CatapultPhase::kStroke ||
            (state.on_ground && state.cable_braking_m_s2 == 0.0 && state.hook == 0.0 &&
             over_deck_m_s > kRollingM_s)) {
            return {"Hold Down to raise the nose"};
        }
    }
    if (on_carrier()) {
        const simulation::AircraftState& state = flight_.simulation().state();
        if (state.catapult == simulation::CatapultPhase::kHeld) {
            return {state.catapult_ready_s > 0.0 ? "Stand by: the catapult fires"
                                                 : "On the catapult: hold = for full throttle, brakes off"};
        }
        if (state.cable_braking_m_s2 > 0.0) {
            return {"Caught: throttle back"};
        }
        return {state.hook > 0.0 ? "On the ship: J raises the hook"
                : definition_.configuration.launch_bar
                    ? "Taxi slowly onto the start of a catapult to fly again"
                    : "On the ship"};
    }
    if (approaching_carrier()) {
        const RunwaySight sight = runway_sight();
        return {
            sight.line_received
                ? std::format("Ship {:.1f} NM: fly the needles to the wires, no flare, full throttle when "
                              "you touch",
                              sight.distance_m / 1852.0)
                : std::format("Ship {:.1f} NM, bearing {:03.0f}: come in from behind it",
                              sight.distance_m / 1852.0,
                              std::fmod(glm::degrees(sight.bearing_rad) + 360.0, 360.0))};
    }
    if (launched_ && near_carrier() && definition_.configuration.hook && navigator_.route() == nullptr) {
        constexpr double kClimbOutM = 1000.0;
        const RunwaySight sight =
            carrier_sight(displayed_, definition_.configuration.hook->tip_body_m, shown_ship_);
        if (displayed_.gear_extension > 0.0 && sight.distance_m < kClimbOutM) {
            return {"Hold Down to climb, then raise the gear with G"};
        }
        return {std::format(
            "Ship {:.1f} NM, bearing {:03.0f}. To land on it: behind it, gear G and hook J down",
            sight.distance_m / 1852.0, std::fmod(glm::degrees(sight.bearing_rad) + 360.0, 360.0))};
    }
    return {navigator_.advice(flight_.simulation().state())};
}

void AirfieldScene::restart() {
    combat_ = {};
    wind_.restart();
    wind_ecef_m_s_ = glm::dvec3(0.0);
    bays_open_ = false;
    bay_opening_ = 0;
    if (missile_) {
        renderer_->remove_ground_mesh(*missile_);
        missile_.reset();
    }
    if (loadout_ != initial_stores_) {
        loadout_ = initial_stores_;
        refresh_stores();
    }
    if (!shared_ship_) {
        ship_steps_ = first_ship_steps_;
        flight_.restart();
    } else if (start_place_ != StartPlace::kCarrier) {
        flight_.restart();
    } else {
        // The ship sailed on.
        const auto ship = track_.pose(static_cast<double>(ship_steps_) * simulation::kStepSeconds);
        ground_.move_to(ship);
        if (const auto start = flight_start(start_place_, definition_.configuration, navigator_.airfield(),
                                            navigator_.field(), ground_, &ship, slot_)) {
            flight_.restart(start.value());
        } else { // It worked before.
            core::log_warning("{}", start.error().message);
            flight_.restart();
        }
    }
    launched_ = false;
    navigator_.restart(flight_.simulation().state());
    flight_.set_runway(navigator_.field());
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
        // The old origin, seen from the new one.
        cloud_origin_m_ -= glm::dvec2((*moved)[3].x, (*moved)[3].z);
    }
    renderer_->set_cloud_origin(cloud_origin_m_);
    const simulation::LocalFrame& frame = anchor_.frame();
    pose_ = {frame.position_to_local(state.position_ecef_m), frame.local_from_ecef() * state.ecef_from_body,
             frame.vector_to_local(state.velocity_ecef_m_s)};
    pose_model();
    pose_combat();
    place_ships(fraction);
    return moved;
}

RunwaySight AirfieldScene::runway_sight() const {
    if (approaching_carrier()) {
        return carrier_sight(displayed_, definition_.configuration.hook->tip_body_m, shown_ship_);
    }
    return navigator_.runway_sight(displayed_);
}

void AirfieldScene::set_canopy_glass(bool visible) {
    for (const Model& model : models_) {
        renderer_->set_glass_visible(model.id, visible);
    }
}

bool AirfieldScene::toggle_bays() {
    if (definition_.model.bays.empty()) {
        return false;
    }
    bays_open_ = !bays_open_;
    return true;
}

void AirfieldScene::move_bays(double elapsed_s) {
    constexpr double kOpeningTimeS = 0.8; // Estimate: launches show the doors open for a second or so.
    const double step = elapsed_s / kOpeningTimeS;
    bay_opening_ = std::clamp(bay_opening_ + (bays_open_ ? step : -step), 0.0, 1.0);
}

void AirfieldScene::pose_combat() {
    const auto& frame = anchor_.frame();
    const bool ground = combat_.ground_target();
    if (range_marker_) {
        renderer_->set_ground_visible(*range_marker_, ground && combat_.target_visible());
        if (ground && combat_.target_visible())
            renderer_->set_ground_transform(*range_marker_,
                                            glm::translate(glm::dmat4(1), combat_position(combat_.target)) *
                                                glm::mat4_cast(frame.local_from_ecef() * combat_.attitude));
    }
    if (opponent_) {
        renderer_->set_model_visible(*opponent_, !ground && combat_.target_visible());
        if (!ground && combat_.target_visible()) {
            const auto pose = glm::translate(glm::dmat4(1), combat_position(combat_.target)) *
                              glm::mat4_cast(frame.local_from_ecef() * combat_.attitude);
            renderer_->set_model_transform(*opponent_, pose * aircraft::body_from_model(definition_.model));
        }
    }
    if (missile_) {
        const auto delta = frame.vector_to_local(combat_.missile - combat_.previous_missile);
        const auto rotation = glm::length(delta) > 1e-6
                                  ? glm::dquat(glm::dvec3(0, 0, -1), glm::normalize(delta))
                                  : pose_.render_from_body;
        renderer_->set_ground_transform(*missile_,
                                        glm::translate(glm::dmat4(1), combat_position(combat_.missile)) *
                                            glm::mat4_cast(rotation));
    }
}
void AirfieldScene::pose_model() {
    const Model& model = models_.at(shown_model_);
    const glm::dmat4 render_from_body =
        glm::translate(glm::dmat4(1.0), pose_.position_m) * glm::mat4_cast(pose_.render_from_body);
    renderer_->set_model_transform(model.id, render_from_body * aircraft::body_from_model(definition_.model));
    if (stores_) {
        renderer_->set_ground_transform(*stores_, render_from_body);
    }
    for (std::size_t i = 0; i < model.surfaces.size(); ++i) {
        renderer_->set_node_motion(model.surfaces[i],
                                   aircraft::surface_rotation(definition_.model.surfaces[i], displayed_));
    }
    for (std::size_t i = 0; i < model.gear.size(); ++i) {
        renderer_->set_node_motion(model.gear[i],
                                   aircraft::gear_rotation(definition_.model.gear[i], displayed_));
    }
    for (std::size_t i = 0; i < model.bays.size(); ++i) {
        renderer_->set_node_motion(model.bays[i],
                                   aircraft::bay_rotation(definition_.model.bays[i], bay_opening_));
    }
}

void AirfieldScene::choose_detail() {
    const std::size_t level = detail_.update(renderer_->model_size_px(models_.at(shown_model_).id));
    if (level == shown_model_) {
        return;
    }
    renderer_->set_model_visible(models_.at(shown_model_).id, false);
    shown_model_ = level;
    pose_model();
    renderer_->set_model_visible(models_.at(shown_model_).id, true);
}

} // namespace circuit::game
