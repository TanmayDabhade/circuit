#pragma once

#include "simulation/aircraft_simulation.h"
#include "simulation/surface_query.h"

#include <optional>
#include <string_view>

namespace circuit::game {

/// Most urgent first. The conditions are in docs/reference/GAMEPLAY.md; its TRAFFIC waits for other aircraft.
enum class Warning {
    kStall,
    kPullUp,
    kRoll,
    kOverG,
    kOverspeed,
    kGear,
    kSinkRate,
    kWings,
    kFlaps,
};

/// The warning and what to do about it.
std::string_view describe(Warning warning);

/// What the warnings look at. Heights are of the wheels, speeds through the air.
struct FlightSituation {
    bool on_ground = false;
    bool has_flown = false; ///< Since the start; before that, retracted gear is no news.
    bool jet = false;       ///< Its flaps retract by themselves.
    double angle_of_attack_rad = 0.0;
    double stall_angle_rad = 1.0;
    double speed_m_s = 0.0;
    double stall_speed_m_s = 0.0; ///< In level flight at this weight, height and flap angle.
    double equivalent_speed_m_s = 0.0;
    double never_exceed_m_s = 1e9;
    double flap_limit_m_s = 1e9; ///< For the present flap angle, equivalent.
    double load_factor = 1.0;
    double max_g = 9.0;
    double min_g = -3.0;
    double bank_rad = 0.0;
    double climb_m_s = 0.0;
    double height_m = 0.0;      ///< Above the ground below.
    double ground_rise_m = 0.0; ///< The ground 6 s ahead, above the ground below.
    double gear_extension = 1.0;
};

FlightSituation situation(const simulation::AircraftSimulation& aircraft,
                          const simulation::SurfaceQuery& ground, bool has_flown,
                          const glm::dvec3& wind_ecef_m_s = glm::dvec3(0.0));

/// The most urgent warning, if any. Nothing warns on the ground.
std::optional<Warning> warning(const FlightSituation& now);

} // namespace circuit::game
