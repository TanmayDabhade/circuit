#pragma once

#include "aircraft/aircraft_definition.h"
#include "aircraft/stores.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/air_combat.h"
#include "game/aircraft_pose.h"
#include "game/canopy.h"
#include "game/cockpit_readings.h"
#include "game/detail_level.h"
#include "game/flight.h"
#include "game/flight_plan.h"
#include "game/flight_start.h"
#include "game/landscape.h"
#include "game/navigator.h"
#include "game/render_anchor.h"
#include "world/carrier_surface.h"
#include "world/field_frame.h"
#include "world/terrain_function.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// One aircraft in the generated world, at one airport: the simulation of it, and the picture.
class AirfieldScene {
public:
    /// Hears what is loaded next. That takes seconds, so the player should see it.
    using Progress = std::function<void(std::string_view what)>;

    /// Loads everything into `renderer`, which must outlive the scene. The sun stays where it is at the time
    /// of the plan.
    static core::Result<AirfieldScene> load(
        rendering::Renderer& renderer, const core::ResourceStore& resources, const FlightPlan& plan,
        const Progress& progress = [](std::string_view) {});

    void step(const simulation::AircraftControls& controls, CombatInput input = {});
    /// The frame that is drawn.
    const simulation::LocalFrame& render_frame() const { return anchor_.frame(); }
    const AirCombat& combat() const { return combat_; }
    glm::dvec3 combat_position(const glm::dvec3& ecef) const {
        return anchor_.frame().position_to_local(ecef);
    }
    /// Puts the aircraft back to its start.
    void restart();
    /// How long the ship has been under way, for all players the same. It stays where it is while the player
    /// is near it, because a deck must not jump.
    void set_ship_time(double seconds);
    /// Whether it crashed or landed.
    const Flight& flight() const { return flight_; }
    struct Advice {
        std::string text;
        bool urgent = false; ///< A warning.
    };
    /// The most urgent warning, or else what to do next to fly a circuit.
    Advice advice() const;
    /// Calls the tower and returns its answer.
    /// `others` are the other players, wherever they are.
    TowerReply call_tower(std::span<const simulation::AircraftState> others = {});
    bool pull_up() const;
    /// Plans a route there from where the aircraft is.
    void set_destination(const world::Airfield& destination, std::optional<Arrival> arrival) {
        navigator_.set_destination(destination, arrival, flight_.simulation().state());
    }
    void clear_destination() { navigator_.clear_destination(); }
    /// The airfield, the route there and its runway.
    const Navigator& navigator() const { return navigator_; }

    /// Places the aircraft for drawing, `fraction` of the way between the last two simulation steps. If that
    /// moves the render frame, returns what takes old render coordinates to new ones.
    std::optional<glm::dmat4> present(double fraction);
    /// Brings the ground around the aircraft up to date, after present().
    core::Result<void> update_landscape(Landscape::Wait wait);
    /// Draws the aircraft as detailed as its size on the screen asks for. After the camera is set.
    void choose_detail();
    /// Whether the most detailed model is drawn, the one whose cockpit can be seen into.
    bool in_full_detail() const { return shown_model_ == 0; }
    /// The runway to land on, as seen from the displayed aircraft; with the hook down and the ship nearer,
    /// the ship's landing area.
    RunwaySight runway_sight() const;
    /// The ship, where it is drawn.
    const world::CarrierPose& carrier() const { return shown_ship_; }
    /// Leaves out the canopy's glass, with its reflections and its tint.
    void set_canopy_glass(bool visible);
    /// Opens the weapon bays, or shuts them, if the aircraft has any. False if it has none.
    bool toggle_bays();
    /// Starts to open or shut the canopy. False if it may not open now: see Canopy.
    bool toggle_canopy() { return canopy_.toggle(displayed_); }
    void move_canopy(double elapsed_s) { canopy_.move(displayed_, elapsed_s); }
    const Canopy& canopy() const { return canopy_; }
    /// How far the canopy has turned from where it is shut, in body axes.
    glm::dmat4 canopy_motion() const;
    bool bays_open() const { return bays_open_; }
    double bay_opening() const { return bay_opening_; }
    /// Moves their doors, before present().
    void move_bays(double elapsed_s);
    /// Height of the ground in the render frame, above or below a place in it.
    double ground_height_m(const glm::dvec3& render_position_m) const;

    /// With the stores of the plan.
    const simulation::AircraftConfiguration& configuration() const { return definition_.configuration; }
    const aircraft::ModelDefinition& model() const { return definition_.model; }
    const aircraft::Loadout& loadout() const { return loadout_; }
    /// Throttle, flap and gear levers that go with the initial state.
    const simulation::AircraftControls& initial_levers() const { return levers_; }
    /// Checksum of the aircraft's definition file.
    const std::string& aircraft_sha256() const { return aircraft_sha256_; }

    /// Where the last present() placed the aircraft.
    const simulation::AircraftState& displayed_state() const { return displayed_; }
    const AircraftPose& aircraft_pose() const { return pose_; }

private:
    /// The aircraft at one level of detail. The nodes are in the order of the definition.
    struct Model {
        rendering::ModelId id;
        std::vector<rendering::NodeId> surfaces;
        std::vector<rendering::NodeId> gear;
        std::vector<rendering::NodeId> bays;
        std::optional<rendering::NodeId> canopy;
    };

    AirfieldScene(rendering::Renderer& renderer, aircraft::AircraftDefinition definition,
                  std::unique_ptr<const world::TerrainFunction> terrain, Landscape landscape,
                  const world::Airfield& airport, const FlightStart& start, Flight flight);

    core::Result<void> load_models(const std::filesystem::path& folder);
    core::Result<void> load_stores(const core::ResourceStore& resources, const aircraft::Loadout& loadout);
    core::Result<void> load_ships(const core::ResourceStore& resources);
    void place_ships(double fraction);
    void place_ship(const std::vector<rendering::GroundMeshId>& meshes, const world::FieldFrame& ship);
    bool approaching_carrier() const;
    /// In the air, with the ship nearer than the airport of the flight.
    bool near_carrier() const;
    bool on_carrier() const;
    /// Brings the model that is shown to where the last present() placed the aircraft.
    void pose_model();

    rendering::Renderer* renderer_;
    aircraft::AircraftDefinition definition_;
    std::string aircraft_sha256_;
    std::unique_ptr<const world::TerrainFunction> terrain_; ///< In one place: others point to it.
    world::CarrierTrack track_ = world::CarrierTrack::off_sterling();
    std::uint64_t ship_steps_ = 0;       ///< Since the start: where on its course the ship is.
    std::uint64_t first_ship_steps_ = 0; ///< Where a flight alone begins.
    bool shared_ship_ = false;
    StartPlace start_place_ = StartPlace::kRunway;
    std::size_t slot_ = 0;
    bool launched_ = false; ///< By a catapult, and not back on land since.
    world::CarrierSurface ground_;
    world::CarrierPose shown_ship_; ///< Where the last present() drew it.
    std::vector<rendering::GroundMeshId> ship_meshes_;
    std::vector<std::vector<rendering::GroundMeshId>> escort_meshes_; ///< As world::escorts().
    Landscape landscape_;
    RenderAnchor anchor_;
    glm::dvec2 cloud_origin_m_{0.0}; ///< How far the anchor has come, east and south.
    Flight flight_;
    Navigator navigator_;
    simulation::AircraftControls levers_;
    AircraftPose pose_;
    simulation::AircraftState displayed_;
    std::vector<Model> models_; ///< From the most detailed to the coarsest. One is shown.
    std::size_t shown_model_ = 0;
    Canopy canopy_;
    bool bays_open_ = false;
    double bay_opening_ = 0.0; ///< 0 shut to 1 open.
    void refresh_stores();
    void pose_combat();
    AirCombat combat_;
    aircraft::Loadout initial_stores_;
    simulation::AircraftConfiguration clean_;
    std::filesystem::path opponent_file_;
    std::optional<rendering::ModelId> opponent_;
    std::optional<rendering::GroundMeshId> missile_;
    std::optional<rendering::GroundMeshId> range_marker_;
    rendering::MaterialId paint_{};
    aircraft::Loadout loadout_;
    std::optional<rendering::GroundMeshId> stores_;
    DetailLevel detail_{0};
};

} // namespace circuit::game
