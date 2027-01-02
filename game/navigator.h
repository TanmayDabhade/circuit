#pragma once

#include "game/circuit_guide.h"
#include "game/cockpit_readings.h"
#include "game/route.h"
#include "game/tower.h"
#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_state.h"
#include "world/field_frame.h"
#include "world/terrain_function.h"

#include <optional>
#include <span>
#include <string>

namespace circuit::game {

/// Knows which airfield the pilot has to do with: its runway, its circuit, its tower, and the route there if
/// it is the destination of a flight from elsewhere.
class Navigator {
public:
    /// `world` must outlive it.
    Navigator(const world::TerrainFunction& world, const simulation::AircraftConfiguration& aircraft,
              const world::Airfield& start);

    /// Plans a route there from where the aircraft is. On the ground the present airfield keeps its runway
    /// and its tower until the aircraft has taken off.
    void set_destination(const world::Airfield& destination, std::optional<Arrival> arrival,
                         const simulation::AircraftState& state);
    /// Where the ship is now: the frame of its landing area. Before every update().
    void move_ship(const world::FieldFrame& landing) { ship_ = landing; }
    /// Plans a route to the ship. Needs move_ship() before.
    void set_ship_destination(const simulation::AircraftState& state);
    bool to_ship() const { return trip_ && trip_->to_ship; }

    /// Adds a place to come by, after those already there and before the arrival. False without a
    /// destination, off the map or when there are as many as there are names.
    bool add_point(const world::MapPositionKm& position_km, const simulation::AircraftState& state);
    /// Takes the last one away that is still ahead. False if there is none.
    bool remove_point(const simulation::AircraftState& state);

    /// Back to the airfield where the flight began or last ended.
    void clear_destination();
    /// The route there. Null without a destination.
    const RouteFollower* route() const { return trip_ ? &trip_->route : nullptr; }

    /// With other stores.
    void update_aircraft(const simulation::AircraftConfiguration& aircraft) { aircraft_ = aircraft; }

    /// After every step of the simulation.
    void update(const simulation::AircraftState& state);
    /// The aircraft is back at its start. The destination stays.
    void restart(const simulation::AircraftState& state);

    const world::Airfield& airfield() const { return airfield_; }
    /// Of its runway, origin in the middle.
    const world::FieldFrame& field() const { return field_; }
    const CircuitGuide& guide() const { return guide_; }

    /// What to do next, without regard to warnings.
    std::string advice(const simulation::AircraftState& state) const;
    TowerReply call_tower(const simulation::AircraftState& state,
                          std::span<const simulation::AircraftState> others);
    RunwaySight runway_sight(const simulation::AircraftState& state) const;
    /// Adds the route to what the displays show.
    void show_route(const simulation::AircraftState& state, CockpitReadings& readings) const;

private:
    struct Trip {
        world::Airfield destination;
        bool to_ship = false;          ///< And to no airfield.
        std::optional<Arrival> wanted; ///< Nothing: whichever suits.
        Arrival arrival = Arrival::kPattern;
        std::vector<RoutePoint> own; ///< The player's points, also those behind.
        std::size_t own_passed = 0;
        bool flown = false;
        std::optional<world::Airfield> departure; ///< Of the route, if it begins with a takeoff.
        RouteFollower route{Route{}};
        double planned_mass_kg = 0.0;
        glm::dvec3 planned_ship_ecef_m{0.0};
    };

    TowerTraffic as_traffic(const simulation::AircraftState& state) const;
    CircuitPosition in_circuit(const simulation::AircraftState& state) const;
    void move_to(const world::Airfield& airfield);
    /// From where the aircraft is, by the points that are ahead.
    void begin(Trip& trip, const simulation::AircraftState& state);
    void plan(Trip& trip, const simulation::AircraftState& state);
    /// For the present weight.
    Route planned(const Trip& trip, const simulation::AircraftState& state,
                  const world::MapPositionKm& from_km) const;
    /// True when the aircraft has arrived.
    bool follow(Trip& trip, const simulation::AircraftState& state);
    bool follow_to_ship(Trip& trip, const simulation::AircraftState& state);

    const world::TerrainFunction* world_;
    simulation::AircraftConfiguration aircraft_;
    world::Airfield start_;
    world::Airfield base_; ///< Where the aircraft last stood.
    world::Airfield airfield_;
    world::FieldFrame field_;
    CircuitGuide guide_;
    Tower tower_;
    std::optional<Trip> trip_;
    std::optional<world::FieldFrame> ship_;
};

} // namespace circuit::game
