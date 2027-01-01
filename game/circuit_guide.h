#pragma once

#include "simulation/aircraft_configuration.h"

#include <glm/vec2.hpp>
#include <string>

namespace circuit::game {

/// Where the aircraft is, for the guide. The runway's own axes: x to the right of the direction of takeoff, y
/// along it, from the runway's middle.
struct CircuitPosition {
    glm::dvec2 field_m{0.0};
    double height_m = 0.0; ///< Of the wheels above the runway.
    double speed_m_s = 0.0;
    double gear_extension = 1.0;
    bool on_ground = true;
    double mass_kg = 0.0; ///< Zero if not known: then the guide uses the speeds of the definition.
};

/// The speed of the final approach. A jet is landed at one angle of attack, so the speed follows the weight;
/// the definition has it for a quarter of the fuel. Light aircraft are flown at the speed in their handbook.
double approach_speed_m_s(const simulation::AircraftConfiguration& aircraft, double mass_kg);

/// What to fly now.
struct CircuitTarget {
    double heading_rad = 0.0; ///< From the direction of takeoff, clockwise, 0 to 2 pi.
    double height_m = 0.0;    ///< Above the runway.
    double speed_m_s = 0.0;
};

/// Leads around the circuit the program is named after: take off, turn left four times, land. Sizes follow
/// from the aircraft's speed, so every aircraft can fly it with gentle turns.
class CircuitGuide {
public:
    enum class Leg { kTakeoff, kClimb, kCrosswind, kDownwind, kBase, kFinal, kRollout, kDone };

    /// `runway_heading_rad` and `elevation_m`, of the runway above the sea, are only used in the text.
    CircuitGuide(const simulation::AircraftConfiguration& aircraft, double runway_length_m,
                 double runway_heading_rad, double elevation_m = 0.0);

    /// Moves on to the next leg when this one is flown. Any number of times per second.
    void update(const CircuitPosition& now);

    Leg leg() const { return leg_; }
    CircuitTarget target() const;
    /// The next thing to do, with the keys, in one line.
    std::string prompt() const;

    double height_m() const { return height_m_; }
    /// Distance of the downwind leg from the runway.
    double width_m() const { return width_m_; }
    double turn_radius_m() const { return turn_radius_m_; }

private:
    double glide_path_m() const;
    /// The speeds, and the sizes that follow from them.
    void set_approach_speed(double approach_m_s);

    simulation::AircraftConfiguration aircraft_;
    double half_runway_m_;
    double runway_heading_rad_;
    double elevation_m_;
    bool jet_;
    bool retractable_gear_;
    bool flap_lever_;
    double height_m_;
    double approach_m_s_ = 0.0;
    double rotation_m_s_ = 0.0;
    double cruise_m_s_ = 0.0;
    double turn_radius_m_ = 0.0;
    double width_m_ = 0.0;
    double final_m_ = 0.0; ///< Length of the straight final leg, to the threshold.

    Leg leg_ = Leg::kTakeoff;
    CircuitPosition now_;
};

} // namespace circuit::game
