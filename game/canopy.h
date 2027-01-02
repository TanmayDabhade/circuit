#pragma once

#include "simulation/aircraft_state.h"

#include <algorithm>
#include <glm/geometric.hpp>

namespace circuit::game {

/// The motor of a canopy. It opens on the ground at no more than taxi speed, and shuts by itself beyond.
class Canopy {
public:
    static constexpr double kTravelTimeS = 8.0; ///< Estimated.
    static constexpr double kHighestM_s = 30.0; ///< Over the Earth. Estimated; the ship sails at 13.

    static bool may_open(const simulation::AircraftState& state) {
        return state.on_ground && glm::length(state.velocity_ecef_m_s) < kHighestM_s;
    }
    /// The other way. Returns false, and stays shut, where it may not open.
    bool toggle(const simulation::AircraftState& state) {
        if (!open_ && !may_open(state)) {
            return false;
        }
        open_ = !open_;
        return true;
    }
    void move(const simulation::AircraftState& state, double elapsed_s) {
        open_ = open_ && may_open(state);
        const double step = elapsed_s / kTravelTimeS;
        opening_ = std::clamp(opening_ + (open_ ? step : -step), 0.0, 1.0);
    }

    bool open() const { return open_; }         ///< Where it is going.
    double opening() const { return opening_; } ///< 0 shut to 1 open.

private:
    bool open_ = false;
    double opening_ = 0.0;
};

} // namespace circuit::game
