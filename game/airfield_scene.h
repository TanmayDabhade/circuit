#pragma once

#include "aircraft/aircraft_definition.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/aircraft_pose.h"
#include "game/circuit_guide.h"
#include "game/flight.h"
#include "game/flight_start.h"
#include "game/local_time.h"
#include "game/tower.h"
#include "world/airfield.h"

#include <chrono>
#include <string>
#include <vector>

namespace circuit::game {

/// The F-16C at an airfield: the simulation of it, and its picture.
class AirfieldScene {
public:
    /// Loads everything into `renderer`, which must outlive the scene. The sun stays where it is at
    /// `local_time`, counted from midnight.
    static core::Result<AirfieldScene> load(rendering::Renderer& renderer,
                                            const core::ResourceStore& resources,
                                            StartPlace place = StartPlace::kRunway,
                                            std::chrono::minutes local_time = kDefaultLocalTime);

    void step(const simulation::AircraftControls& controls);
    /// Puts the aircraft back to its start.
    void restart();
    /// Whether it crashed or landed.
    const Flight& flight() const { return flight_; }
    /// The most urgent warning, or else what to do next to fly a circuit.
    std::string advice() const;
    /// Calls the tower and returns its answer.
    std::string call_tower();

    /// Places the aircraft for drawing, `fraction` of the way between the last two simulation steps.
    void present(double fraction);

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
                  const world::FlatAirfieldSurface& ground, const FlightStart& start, Flight flight);

    TowerTraffic pilot_as_traffic() const;

    rendering::Renderer* renderer_;
    aircraft::AircraftDefinition definition_;
    std::string aircraft_sha256_;
    world::FlatAirfieldSurface ground_;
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
