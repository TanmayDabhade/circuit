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
Instruments instruments(const simulation::AircraftState& state);
core::Image instrument_panel(const simulation::AircraftState& state);
} // namespace circuit::game
