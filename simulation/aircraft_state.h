#pragma once

#include <array>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace circuit::simulation {

struct WheelState {
    double compression_m = 0;
    double normal_n = 0;
    double slip_m_s = 0;
};

enum class CatapultPhase {
    kFree,   ///< Not on a catapult.
    kHeld,   ///< The launch bar is in the shuttle, and a holdback keeps the aircraft where it is.
    kStroke, ///< On its way.
};

/// The authoritative state of one aircraft at the end of a step.
///
/// Body axes: +X right wing, +Y up through the canopy, -Z out of the nose. The origin is the point the asset
/// and the configuration call the aircraft origin, not the centre of gravity.
struct AircraftState {
    glm::dvec3 position_ecef_m{0.0};
    /// Relative to the rotating Earth. Zero means parked.
    glm::dvec3 velocity_ecef_m_s{0.0};
    /// Unit quaternion taking body vectors to ECEF. glm stores and constructs it as (w, x, y, z).
    glm::dquat ecef_from_body{1.0, 0.0, 0.0, 0.0};
    /// Right-handed about the body axes, relative to the Earth: +x pitches the nose up, +y yaws the nose
    /// LEFT, +z rolls the LEFT wing down. See PilotRates for cockpit signs.
    glm::dvec3 angular_velocity_body_rad_s{0.0};

    double fuel_kg = 0.0;

    // Actuators: where things are, as opposed to where the pilot commanded them.
    double elevator = 0.0;       ///< [-1, 1], same sign as AircraftControls::pitch.
    double aileron = 0.0;        ///< [-1, 1], same sign as AircraftControls::roll.
    double rudder = 0.0;         ///< [-1, 1], same sign as AircraftControls::yaw.
    double throttle = 0.0;       ///< [0, 1], 0 until the engine runs.
    double engine_speed = 1.0;   ///< 0 stands still, 1 is idle and everything above it.
    double gear_extension = 1.0; ///< 0 is up and locked, 1 is down and locked.

    double speed_brake = 0.0; ///< 0 is shut, 1 is open as far as it goes in the air.
    double hook = 0.0;        ///< Arresting hook: 0 is up, 1 is down.
    /// How hard an arresting cable brakes the aircraft. Zero while it has caught none.
    double cable_braking_m_s2 = 0.0;

    CatapultPhase catapult = CatapultPhase::kFree;
    double catapult_ready_s = 0.0; ///< Since when full throttle and free brakes ask for the launch.
    double catapult_end_m_s = 0.0; ///< Over the deck, where the stroke ends.

    double trailing_edge_flap_rad = 0.0;
    double leading_edge_flap_rad = 0.0;
    double angle_of_attack_rad = 0.0;
    double sideslip_rad = 0.0;
    double load_factor = 0.0;

    double nose_wheel_rad = 0.0;        ///< Turned to the right is positive. 0 for a freely swivelling one.
    std::array<WheelState, 3> wheels{}; ///< Nose, left main, right main.
    bool on_ground = false;             ///< At least one wheel is in contact.
    double since_liftoff_s = 3.0;       ///< Pitch response blends to airborne authority over three seconds.
};

/// Body rates with the signs a pilot expects: nose up, nose right, right wing down positive.
struct PilotRates {
    double pitch_rad_s = 0.0;
    double yaw_rad_s = 0.0;
    double roll_rad_s = 0.0;
};

inline PilotRates pilot_rates(const glm::dvec3& angular_velocity_body_rad_s) {
    return {angular_velocity_body_rad_s.x, -angular_velocity_body_rad_s.y, -angular_velocity_body_rad_s.z};
}

} // namespace circuit::simulation
