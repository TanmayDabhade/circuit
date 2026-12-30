#pragma once

#include "aircraft/aircraft_definition.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/aircraft_pose.h"
#include "simulation/aircraft_simulation.h"
#include "world/airfield.h"

#include <string>
#include <vector>

namespace circuit::game {

/// The F-16C parked on a runway: the simulation of it, and its picture.
class AirfieldScene {
public:
    /// Loads everything into `renderer`, which must outlive the scene.
    static core::Result<AirfieldScene> load(rendering::Renderer& renderer,
                                            const core::ResourceStore& resources);

    void step(const simulation::AircraftControls& controls);

    /// Places the aircraft for drawing, `fraction` of the way between the last two simulation steps.
    void present(double fraction);

    const simulation::AircraftConfiguration& configuration() const { return definition_.configuration; }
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

    AirfieldScene(rendering::Renderer& renderer, aircraft::AircraftDefinition definition);

    rendering::Renderer* renderer_;
    aircraft::AircraftDefinition definition_;
    std::string aircraft_sha256_;
    world::FlatAirfieldSurface ground_;
    simulation::AircraftSimulation simulation_;
    AircraftPose pose_;
    simulation::AircraftState displayed_;
    rendering::ModelId model_{0};
    std::vector<MovingSurface> surfaces_;
};

} // namespace circuit::game
