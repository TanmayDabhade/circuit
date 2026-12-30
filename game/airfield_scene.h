#pragma once

#include "aircraft/aircraft_definition.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/aircraft_pose.h"
#include "game/circuit_guide.h"
#include "game/flight.h"
#include "game/flight_start.h"
#include "game/landscape.h"
#include "game/local_time.h"
#include "game/render_anchor.h"
#include "game/tower.h"
#include "world/field_frame.h"
#include "world/terrain_function.h"
#include "world/terrain_surface.h"

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace circuit::game {

/// The F-16C in the generated world, at first at its starting airfield: the simulation of it, and the
/// picture.
class AirfieldScene {
public:
    /// Loads everything into `renderer`, which must outlive the scene. The sun stays where it is at
    /// `local_time`, counted from midnight.
    static core::Result<AirfieldScene> load(rendering::Renderer& renderer,
                                            const core::ResourceStore& resources,
                                            StartPlace place = StartPlace::kRunway,
                                            std::chrono::minutes local_time = kDefaultLocalTime);

    void step(const simulation::AircraftControls& controls);
    /// Begins a new flight at another place and time of day.
    core::Result<void> begin(StartPlace place, std::chrono::minutes local_time);
    /// Puts the aircraft back to its start.
    void restart();
    /// Whether it crashed or landed.
    const Flight& flight() const { return flight_; }
    struct Advice {
        std::string text;
        bool urgent = false; ///< A warning.
    };
    /// The most urgent warning, or else what to do next to fly a circuit.
    Advice advice() const;
    /// Calls the tower and returns its answer.
    std::string call_tower();

    /// Places the aircraft for drawing, `fraction` of the way between the last two simulation steps. If that
    /// moves the render frame, returns what takes old render coordinates to new ones.
    std::optional<glm::dmat4> present(double fraction);
    /// Brings the ground around the aircraft up to date, after present().
    core::Result<void> update_landscape(Landscape::Wait wait);
    /// Height of the ground in the render frame, above or below a place in it.
    double ground_height_m(const glm::dvec3& render_position_m) const;

    const simulation::AircraftConfiguration& configuration() const { return definition_.configuration; }
    /// Throttle, flap and gear levers that go with the initial state.
    const simulation::AircraftControls& initial_levers() const { return levers_; }
    /// Checksum of the aircraft's definition file.
    const std::string& aircraft_sha256() const { return aircraft_sha256_; }

    /// Where the last present() placed the aircraft.
    const simulation::AircraftState& displayed_state() const { return displayed_; }
    const AircraftPose& aircraft_pose() const { return pose_; }

private:
    struct MovingSurface {
        aircraft::ControlSurface definition;
        rendering::NodeId node;
    };

    struct MovingGear {
        aircraft::GearPart definition;
        rendering::NodeId node;
    };

    AirfieldScene(rendering::Renderer& renderer, aircraft::AircraftDefinition definition,
                  std::unique_ptr<const world::TerrainFunction> terrain, Landscape landscape,
                  const FlightStart& start, Flight flight);

    TowerTraffic pilot_as_traffic() const;

    rendering::Renderer* renderer_;
    aircraft::AircraftDefinition definition_;
    std::string aircraft_sha256_;
    std::unique_ptr<const world::TerrainFunction> terrain_; ///< In one place: others point to it.
    world::TerrainSurface ground_;
    Landscape landscape_;
    world::Airfield airfield_;
    world::FieldFrame field_;
    RenderAnchor anchor_;
    Flight flight_;
    CircuitGuide guide_;
    Tower tower_;
    simulation::AircraftControls levers_;
    AircraftPose pose_;
    simulation::AircraftState displayed_;
    rendering::ModelId model_{0};
    std::vector<MovingSurface> surfaces_;
    std::vector<MovingGear> gear_;
};

} // namespace circuit::game
