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
    /// Towards the right of the runway and along it.
    glm::dvec2 wind_m_s{0.0};
};

/// The speed of the final approach. A jet is landed at one angle of attack, so the speed follows the weight;
/// the definition has it for a quarter of the fuel. Light aircraft are flown at the speed in their handbook.
double approach_speed_m_s(const simulation::AircraftConfiguration& aircraft, double mass_kg);

/// What to fly now.
struct CircuitTarget {
    /// For the nose, from the direction of takeoff, clockwise, 0 to 2 pi. Against the wind in the air.
    double heading_rad = 0.0;
    double height_m = 0.0; ///< Above the runway.
    double speed_m_s = 0.0;
};

/// To which side of the runway the circuit is flown. Its turns are all to that side.
enum class CircuitSide { kLeft, kRight };

/// Leads around the circuit the program is named after: take off, turn left four times, land. Where hills are
/// in the way on the left it is flown on the right. Sizes follow
/// from the aircraft's speed, so every aircraft can fly it with gentle turns.
class CircuitGuide {
public:
    enum class Leg { kTakeoff, kClimb, kCrosswind, kDownwind, kBase, kFinal, kRollout, kDone };

    /// `runway_heading_rad` and `elevation_m`, of the runway above the sea, are only used in the text.
    CircuitGuide(const simulation::AircraftConfiguration& aircraft, double runway_length_m,
                 double runway_heading_rad, double elevation_m = 0.0, CircuitSide side = CircuitSide::kLeft);

    /// Moves on to the next leg when this one is flown. Any number of times per second.
    void update(const CircuitPosition& now);

    /// For who comes from elsewhere and flies this leg now. On final `level_m` is the height above the runway
    /// to hold until the glide path comes down to it.
    void join(Leg leg, double level_m);
    void join(Leg leg) { join(leg, usual_final_height_m()); }

    Leg leg() const { return leg_; }
    CircuitTarget target() const;
    /// The next thing to do, with the keys, in one line.
    std::string prompt() const;

    CircuitSide side() const { return right_ ? CircuitSide::kRight : CircuitSide::kLeft; }
    double height_m() const { return height_m_; }
    /// Distance of the downwind leg from the runway.
    double width_m() const { return width_m_; }
    double turn_radius_m() const { return turn_radius_m_; }
    /// Length of the straight final leg, to the threshold.
    double final_m() const { return final_m_; }
    /// On the base leg, and on final until the glide path is met.
    double final_height_m() const { return final_height_m_; }
    /// The speed on all legs but the last two, and on those.
    double circuit_speed_m_s() const { return cruise_m_s_; }
    /// Whether the glide path has come down to that height.
    bool on_glide_path() const { return glide_path_m() <= final_height_m_; }

private:
    double usual_final_height_m() const { return 0.6 * height_m_; }
    CircuitTarget target_on_the_left() const;
    double glide_path_m() const;
    /// The speeds, and the sizes that follow from them.
    void set_approach_speed(double approach_m_s);

    simulation::AircraftConfiguration aircraft_;
    double half_runway_m_;
    double runway_heading_rad_;
    double elevation_m_;
    bool right_; ///< Everything inside is for a circuit on the left, seen in a mirror.
    bool jet_;
    bool retractable_gear_;
    bool flap_lever_;
    double height_m_;
    double final_height_m_;
    double approach_m_s_ = 0.0;
    double rotation_m_s_ = 0.0;
    double cruise_m_s_ = 0.0;
    double turn_radius_m_ = 0.0;
    double width_m_ = 0.0;
    double final_m_ = 0.0;

    Leg leg_ = Leg::kTakeoff;
    CircuitPosition now_; ///< Mirrored too.
};

} // namespace circuit::game
