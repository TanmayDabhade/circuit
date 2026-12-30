#pragma once

#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_controls.h"
#include "simulation/aircraft_state.h"
#include "simulation/environment_state.h"
#include "simulation/simulation_event.h"
#include "simulation/simulation_snapshot.h"
#include "simulation/surface_query.h"

namespace circuit::simulation {

/// Contract v2 uses air-relative forces, thrust, fuel and body-rate response for configured wings.
/// Ground contact holds the aircraft stationary until wheel dynamics are available.
///
/// Advances one aircraft in fixed steps of kStepSeconds.
///
/// SCOPE OF CONTRACT VERSION 1: there is no aerodynamics, thrust or fuel burn. Actuators follow the controls;
/// an airborne aircraft falls under gravity alone; one that touches the ground stops there. This exercises
/// the interfaces and gives them analytic tests. docs/engineering/CODEX_HANDOFF.md describes the real model.
///
/// Not thread-safe. One thread owns the object; other threads get snapshots by value.
class AircraftSimulation {
public:
    /// The configuration is copied. The state's attitude is normalized.
    AircraftSimulation(AircraftConfiguration configuration, const AircraftState& initial_state);

    /// Runs one step. Order: sanitize controls, move actuators, sum accelerations, integrate velocity, then
    /// position and attitude, resolve ground contact, advance the clock. Events carry the new tick.
    void step(const AircraftControls& controls, const EnvironmentState& environment,
              const SurfaceQuery& surface);

    /// Replaces the state without interpolating from the old one, for repositioning.
    void reset(const AircraftState& state);

    const AircraftConfiguration& configuration() const { return configuration_; }
    const AircraftState& state() const { return snapshot_.current; }
    const SimulationSnapshot& snapshot() const { return snapshot_; }
    /// Events of the most recent step. Valid until the next step.
    const SimulationEventBuffer& events() const { return events_; }

private:
    void move_actuators(AircraftState& state, const AircraftControls& controls);
    void resolve_ground_contact(AircraftState& state, const SurfaceQuery& surface);

    AircraftConfiguration configuration_;
    SimulationSnapshot snapshot_;
    SimulationEventBuffer events_;
};

/// A stationary aircraft standing on its wheels at `position` (its height is replaced by the ground's).
AircraftState parked_state(const AircraftConfiguration& configuration, const GeodeticPosition& position,
                           double heading_rad, const SurfaceQuery& surface);

} // namespace circuit::simulation
