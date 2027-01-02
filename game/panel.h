#pragma once
#include "engine/core/image.h"
#include "simulation/aircraft_state.h"

namespace circuit::game {
struct Instruments {
    double speed_kt;
    double altitude_ft;
    double climb_fpm;
    int heading_deg;
    double pitch_rad;
    double bank_rad;
};
/// The speed is through the air, level.
Instruments instruments(const simulation::AircraftState& state,
                        const glm::dvec3& wind_ecef_m_s = glm::dvec3(0.0));
core::Image instrument_panel(const simulation::AircraftState& state,
                             const glm::dvec3& wind_ecef_m_s = glm::dvec3(0.0));
} // namespace circuit::game
