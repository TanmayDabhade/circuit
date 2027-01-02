#include "game/circuit_guide.h"

#include "game/weather.h"

#include "simulation/environment_state.h"
#include "world/approach_guidance.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <string_view>
#include <variant>

namespace circuit::game {
namespace {

constexpr double kFoot = 0.3048;
constexpr double kKnot = 1852.0 / 3600.0;
constexpr double kTurnBankRad = glm::radians(25.0);
/// Between the turns off the runway's line and back onto it.
constexpr double kStraightM = 500.0;
/// Level flight on the runway's line before the glide path comes down to the aircraft.
constexpr double kLevelFinalS = 20.0;
/// Until a turn has begun in earnest.
constexpr double kRollInS = 1.0;
/// Higher than any bounce.
constexpr double kAirborneM = 15.0;

double wrapped(double angle_rad) {
    constexpr double kTurn = 2.0 * std::numbers::pi;
    return angle_rad - kTurn * std::floor(angle_rad / kTurn);
}

double turn_radius_at(double speed_m_s) {
    return speed_m_s * speed_m_s / (simulation::kStandardGravityM_s2 * std::tan(kTurnBankRad));
}

int rounded(double value, int step) {
    return static_cast<int>(std::lround(value / step)) * step;
}

} // namespace

double approach_speed_m_s(const simulation::AircraftConfiguration& aircraft, double mass_kg) {
    const double at_quarter_fuel_kg =
        aircraft.empty_mass_kg + aircraft.payload_mass_kg + 0.25 * aircraft.fuel_capacity_kg;
    const bool jet = std::holds_alternative<simulation::JetParameters>(aircraft.engine);
    // Lift grows with the square of the speed.
    return aircraft.response.approach_m_s * (jet ? std::sqrt(mass_kg / at_quarter_fuel_kg) : 1.0);
}

CircuitGuide::CircuitGuide(const simulation::AircraftConfiguration& aircraft, double runway_length_m,
                           double runway_heading_rad, double elevation_m, CircuitSide side)
    : aircraft_(aircraft), half_runway_m_(runway_length_m / 2.0), runway_heading_rad_(runway_heading_rad),
      elevation_m_(elevation_m), right_(side == CircuitSide::kRight),
      jet_(std::holds_alternative<simulation::JetParameters>(aircraft.engine)),
      retractable_gear_(aircraft.retractable_gear),
      flap_lever_(!aircraft.flaps.automatic && aircraft.flaps.settings.size() > 1),
      // The usual heights: 1,000 ft above the field, 1,500 ft for large and turbine aircraft (FAA AIM 4-3-3).
      height_m_((jet_ ? 1500.0 : 1000.0) * kFoot), final_height_m_(usual_final_height_m()) {
    set_approach_speed(aircraft.response.approach_m_s);
}

void CircuitGuide::set_approach_speed(double approach_m_s) {
    approach_m_s_ = approach_m_s;
    // About the speed at which the simulation lets the nose rise.
    rotation_m_s_ = 0.9 * approach_m_s;
    cruise_m_s_ = 1.3 * approach_m_s;
    turn_radius_m_ = turn_radius_at(cruise_m_s_);
    width_m_ = 2.0 * turn_radius_m_ + kStraightM;
    // The glide path is met at 60% of that height, from below, after some level flight to line up in.
    final_m_ = usual_final_height_m() / std::tan(glm::radians(world::ApproachGuidance::kGlidePathDeg)) -
               world::ApproachGuidance::kAimPointM + kLevelFinalS * approach_m_s;
}

void CircuitGuide::join(Leg leg, double level_m) {
    leg_ = leg;
    final_height_m_ = level_m;
}

void CircuitGuide::update(const CircuitPosition& now) {
    now_ = now;
    if (right_) {
        now_.field_m.x = -now_.field_m.x;
    }
    if (now.mass_kg > 0.0) {
        set_approach_speed(approach_speed_m_s(aircraft_, now.mass_kg));
    }
    const bool airborne = !now.on_ground && now.height_m > kAirborneM;
    const bool before_landing = leg_ != Leg::kTakeoff && leg_ != Leg::kRollout && leg_ != Leg::kDone;
    if (before_landing && now.on_ground) {
        leg_ = Leg::kRollout;
    }
    switch (leg_) {
    case Leg::kTakeoff:
    case Leg::kRollout:
    case Leg::kDone:
        if (airborne) {
            leg_ = Leg::kClimb;
        } else if (leg_ == Leg::kRollout && now.speed_m_s < 1.0) {
            leg_ = Leg::kDone;
        }
        break;
    case Leg::kClimb:
        if (now.field_m.y > half_runway_m_ && now.height_m > 0.6 * height_m_) {
            leg_ = Leg::kCrosswind;
        }
        break;
    case Leg::kCrosswind:
        if (now_.field_m.x < -(width_m_ - turn_radius_m_)) {
            leg_ = Leg::kDownwind;
        }
        break;
    case Leg::kDownwind:
        if (now.field_m.y < -(half_runway_m_ + final_m_)) {
            leg_ = Leg::kBase;
        }
        break;
    case Leg::kBase:
        // From the speed of the moment: whoever has slowed down turns in less room.
        if (now_.field_m.x > -(turn_radius_at(now.speed_m_s) + kRollInS * now.speed_m_s)) {
            leg_ = Leg::kFinal;
        }
        break;
    case Leg::kFinal:
        if (airborne && now.field_m.y > 0.0) {
            join(Leg::kClimb); // Went around.
        }
        break;
    }
}

double CircuitGuide::glide_path_m() const {
    const double to_aim_m = -(now_.field_m.y + half_runway_m_) + world::ApproachGuidance::kAimPointM;
    return std::max(to_aim_m, 0.0) * std::tan(glm::radians(world::ApproachGuidance::kGlidePathDeg));
}

CircuitTarget CircuitGuide::target() const {
    CircuitTarget aim = target_on_the_left();
    if (right_) {
        aim.heading_rad = wrapped(-aim.heading_rad);
    }
    if (!now_.on_ground) {
        // The speed of the moment is over the ground, close enough to the one through the air for this.
        aim.heading_rad = wrapped(heading_for_course(aim.heading_rad, now_.wind_m_s, now_.speed_m_s));
    }
    return aim;
}

CircuitTarget CircuitGuide::target_on_the_left() const {
    constexpr double kLeft = 1.5 * std::numbers::pi;
    constexpr double kBack = std::numbers::pi;
    constexpr double kRight = 0.5 * std::numbers::pi;
    // Steers back to the leg's line: 30 degrees when it is a quarter of a turn radius away.
    const auto correction = [&](double to_the_left_m) {
        return glm::radians(std::clamp(120.0 * to_the_left_m / turn_radius_m_, -30.0, 30.0));
    };
    const glm::dvec2& at = now_.field_m;
    switch (leg_) {
    case Leg::kTakeoff:
    case Leg::kClimb:
        return {wrapped(correction(-at.x)), height_m_, cruise_m_s_};
    case Leg::kCrosswind:
        return {kLeft, height_m_, cruise_m_s_};
    case Leg::kDownwind:
        return {wrapped(kBack + correction(at.x + width_m_)), height_m_, cruise_m_s_};
    case Leg::kBase:
        return {wrapped(kRight + correction(at.y + half_runway_m_ + final_m_ + turn_radius_m_)),
                final_height_m_, approach_m_s_};
    case Leg::kFinal:
        return {wrapped(correction(-at.x)), std::min(glide_path_m(), final_height_m_), approach_m_s_};
    case Leg::kRollout:
    case Leg::kDone:
        break;
    }
    return {};
}

std::string CircuitGuide::prompt() const {
    const CircuitTarget aim = target();
    const auto heading = [&] {
        // On final a correction of a few degrees matters, and would be lost in larger steps.
        const int step = leg_ == Leg::kFinal ? 1 : 5;
        const int degrees = rounded(glm::degrees(wrapped(runway_heading_rad_ + aim.heading_rad)), step) % 360;
        return std::format("{:03}", degrees == 0 ? 360 : degrees);
    };
    // As the altimeter shows it: above the sea.
    const int height_ft = rounded((aim.height_m + elevation_m_) / kFoot, 50);
    const std::string_view turn = right_ ? "right" : "left";
    const int speed_kt = rounded(aim.speed_m_s / kKnot, 5);
    switch (leg_) {
    case Leg::kTakeoff:
        return now_.speed_m_s < rotation_m_s_ ? "Take off: hold = for full throttle, steer with Z and X"
                                              : "Hold Down to raise the nose gently";
    case Leg::kClimb:
        if (retractable_gear_ && now_.gear_extension > 0.0 && now_.height_m < 0.6 * height_m_) {
            return "Raise the gear with G and keep climbing";
        }
        return std::format("Climb straight ahead, heading {}, to {} ft", heading(), height_ft);
    case Leg::kCrosswind:
        return std::format("Turn {} to heading {}, level at {} ft, {} kt", turn, heading(), height_ft,
                           speed_kt);
    case Leg::kDownwind:
        if (now_.field_m.y < -half_runway_m_ && retractable_gear_ && now_.gear_extension < 1.0) {
            return "Lower the gear with G";
        }
        return std::format("Fly heading {} at {} ft, {} kt, the runway on your {}", heading(), height_ft,
                           speed_kt, turn);
    case Leg::kBase:
        return std::format("Turn {} to heading {}, descend to {} ft, slow to {} kt{}", turn, heading(),
                           height_ft, speed_kt, flap_lever_ ? ", flaps down with ]" : "");
    case Leg::kFinal: {
        if (retractable_gear_ && now_.gear_extension < 1.0) {
            return "Lower the gear with G";
        }
        // Half of what the approach lights show as one light more or less, but never finer than 5 m.
        const double tolerance_m = std::max(aim.height_m * 0.1, 5.0);
        const double off_m = now_.height_m - aim.height_m;
        // Before the path comes down to the aircraft there is nothing to follow but the altimeter.
        const bool before_path = glide_path_m() > aim.height_m;
        const std::string height = off_m > tolerance_m    ? "too high, less power"
                                   : off_m < -tolerance_m ? "too low, more power"
                                   : before_path ? std::format("hold {} ft until the glide path", height_ft)
                                                 : "on the glide path";
        // Half a degree, seen from the middle of the runway, but never beside the runway.
        const double beside_m = std::clamp(-now_.field_m.y * std::tan(glm::radians(0.5)), 12.0, 60.0);
        const double right_m = right_ ? -now_.field_m.x : now_.field_m.x;
        const std::string_view side = right_m > beside_m    ? "go left"
                                      : right_m < -beside_m ? "go right"
                                                            : "lined up";
        return std::format("Land: heading {}, {} kt, {}, {}", heading(), speed_kt, side, height);
    }
    case Leg::kRollout:
        return "Throttle back with -, brake with B";
    case Leg::kDone:
        return "Circuit complete. Backspace starts again";
    }
    return {};
}

} // namespace circuit::game
