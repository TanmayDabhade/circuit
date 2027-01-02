#pragma once

#include "aircraft/stores.h"
#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_controls.h"
#include "simulation/aircraft_state.h"
#include "simulation/geodesy.h"
#include "world/carrier.h"

#include <cstddef>
#include <glm/vec3.hpp>
#include <optional>
#include <string_view>
#include <vector>

namespace circuit::game {

/// Where the pilot's hands and feet have the controls. Keys jump from nothing to everything; hands do not.
struct HandPositions {
    double pitch = 0.0; ///< Signs as in AircraftControls.
    double roll = 0.0;
    double yaw = 0.0;
    double throttle = 0.0;
    double brake_left = 0.0;
    double brake_right = 0.0;
    double gear_handle = 1.0; ///< 0 up, 1 down.

    /// At once.
    static HandPositions at(const simulation::AircraftControls& controls);
    /// Moves towards the commands as fast as a hand would.
    void follow(const simulation::AircraftControls& controls, double elapsed_s);
};

/// The runway to land on, from the aircraft.
struct RunwaySight {
    glm::dvec3 direction_body{0.0, 0.0,
                              -1.0}; ///< Towards the place where the wheels should touch. Unit length.
    double distance_m = 0.0;         ///< To the threshold.
    double bearing_rad = 0.0;        ///< Of the threshold, from north.
    /// As the instrument landing system measures: from its antenna behind the far end, positive right of the
    /// runway's line, and above the glide path.
    double right_of_line_rad = 0.0;
    double above_path_rad = 0.0;
    /// Deflections at which the bars reach their ends.
    double full_line_rad = 0.0;
    double full_path_rad = 0.0;
    bool line_received = false; ///< Before the threshold and within reach of the beam.
    bool path_received = false;
};

/// `state` with a runway of this length, whose threshold is on the ground there.
RunwaySight runway_sight(const simulation::AircraftState& state,
                         const simulation::GeodeticPosition& threshold, double heading_rad, double length_m,
                         double width_m);

/// The same for the landing area of a ship: the slope is that of its landing light, measured at the end of
/// the hook, and the direction is towards where that should touch.
RunwaySight carrier_sight(const simulation::AircraftState& state, const glm::dvec3& hook_end_body_m,
                          const world::CarrierPose& carrier);

/// A point of the route, from the aircraft.
struct SteerPoint {
    std::string_view name;    ///< Of a constant.
    double bearing_rad = 0.0; ///< From north.
    double distance_m = 0.0;
    double altitude_ft = 0.0;
};

/// What the instruments and controls in the cockpit show.
struct CockpitReadings {
    double airspeed_kt = 0.0; ///< Equivalent airspeed, within 1% of calibrated below 300 kt and 10,000 ft.
    double mach = 0.0;
    double altitude_ft = 0.0;
    double climb_fpm = 0.0;
    double pitch_rad = 0.0;
    double bank_rad = 0.0; ///< Right wing down is positive.
    double heading_rad = 0.0;
    double angle_of_attack_deg = 0.0;
    double load_factor = 1.0;
    double fuel_lb = 0.0;
    double full_fuel_lb = 0.0; ///< With all tanks full.
    double fuel_flow_pph = 0.0;
    double gear_extension = 1.0;
    double bay_opening = 0.0; ///< Doors of the weapon bays: 0 shut to 1 open.
    double speed_brake = 0.0; ///< 0 shut to 1 open.
    double hook = 0.0;        ///< 0 up to 1 down.
    bool on_ground = false;
    /// Of the aircraft over the ground, in body axes.
    glm::dvec3 velocity_body_m_s{0.0, 0.0, 0.0};
    HandPositions hands;
    bool armed = false;
    aircraft::Loadout loadout;
    std::optional<RunwaySight> runway; ///< Shown in the air.
    std::vector<SteerPoint> route;     ///< To the destination; empty without one.
    std::size_t next_point = 0;        ///< Of the route.
    double gross_weight_lb = 0.0;

    // The simulation has no such quantities. These follow the throttle and the altitude.
    double engine_rpm_percent = 0.0;
    double nozzle_percent = 0.0;
    double turbine_temperature_c = 0.0;
    double oil_pressure_psi = 0.0;
    double cabin_altitude_ft = 0.0;
    bool powered = true; ///< The generator or, in the air, a battery feeds the displays.
};

/// Where to fly now: the next point of the route, or the runway.
std::optional<SteerPoint> steering(const CockpitReadings& readings);

CockpitReadings cockpit_readings(const simulation::AircraftConfiguration& aircraft,
                                 const simulation::AircraftState& state, const HandPositions& hands,
                                 const aircraft::Loadout& loadout = {});

} // namespace circuit::game
