#pragma once

#include "aircraft/stores.h"
#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_controls.h"
#include "simulation/aircraft_state.h"

#include <glm/vec3.hpp>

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
    double fuel_flow_pph = 0.0;
    double gear_extension = 1.0;
    bool on_ground = false;
    /// Of the aircraft over the ground, in body axes.
    glm::dvec3 velocity_body_m_s{0.0, 0.0, 0.0};
    HandPositions hands;
    aircraft::Loadout loadout;
    double gross_weight_lb = 0.0;

    // The simulation has no such quantities. These follow the throttle and the altitude.
    double engine_rpm_percent = 0.0;
    double nozzle_percent = 0.0;
    double turbine_temperature_c = 0.0;
    double oil_pressure_psi = 0.0;
    double cabin_altitude_ft = 0.0;
};

CockpitReadings cockpit_readings(const simulation::AircraftConfiguration& aircraft,
                                 const simulation::AircraftState& state, const HandPositions& hands,
                                 const aircraft::Loadout& loadout = {});

} // namespace circuit::game
