#pragma once

#include "aircraft/aircraft_definition.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/air_effects.h"
#include "game/multiplayer.h"
#include "simulation/geodesy.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace circuit::game {

/// Draws the aircraft of the other players.
class OtherAircraft {
public:
    /// Both must outlive it.
    OtherAircraft(rendering::Renderer& renderer, const core::ResourceStore& resources)
        : renderer_(&renderer), resources_(&resources) {}

    /// Once per frame, where the pilots are in the frame that is drawn. Loads at most one model at a time;
    /// it is kept for the next pilot when one leaves.
    core::Result<void> update(std::span<const OtherPilot> pilots, const simulation::LocalFrame& frame);

    /// What the air shows around them. The pilots must outlive the result.
    void add_jets(std::span<const OtherPilot> pilots, std::vector<AirEffects::Jet>& jets) const;

private:
    struct Model {
        std::string aircraft;
        std::optional<std::uint16_t> pilot;
        rendering::ModelId id;
        aircraft::ModelDefinition description;
        simulation::AircraftConfiguration configuration;
        std::vector<rendering::NodeId> surfaces;
        std::vector<rendering::NodeId> gear;
        std::vector<rendering::NodeId> bays;
    };
    core::Result<Model> load(const std::string& aircraft) const;
    void pose(const Model& model, const OtherPilot& pilot, const simulation::LocalFrame& frame) const;

    rendering::Renderer* renderer_;
    const core::ResourceStore* resources_;
    std::vector<Model> models_;
};

} // namespace circuit::game
