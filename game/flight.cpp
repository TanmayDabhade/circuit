#include "game/flight.h"

#include "game/flight_step.h"
#include "simulation/simulation_clock.h"
#include "world/carrier.h"

#include <algorithm>
#include <cmath>
#include <variant>

namespace circuit::game {
namespace {

/// In the air for less, it is a bounce and part of the same landing, or a hop during the takeoff run.
constexpr double kFlownS = 3.0;
/// Lightly built aircraft break at half as much again as their limits; jets keep themselves within theirs.
constexpr double kBreakingLoad = 1.5;

} // namespace

core::Result<Flight> Flight::create(const simulation::AircraftConfiguration& aircraft,
                                    const FlightStart& start, const world::FieldFrame& runway) {
    const auto limits = touchdown_limits(aircraft);
    if (!limits) {
        return limits.error();
    }
    return Flight(aircraft, start, runway, limits.value());
}

void Flight::step(const simulation::AircraftControls& controls, const simulation::SurfaceQuery& ground,
                  const world::FieldFrame* deck, const glm::dvec3& wind_ecef_m_s) {
    if (crash_) {
        return;
    }
    step_in_standard_air(simulation_, controls, ground, wind_ecef_m_s);
    crash_ = judge_step(ground, deck);
    if (crash_) {
        // Everything stops at once, in both states of the snapshot, so nothing drifts on (defect P08).
        simulation::AircraftState wreck = simulation_.state();
        wreck.velocity_ecef_m_s = glm::dvec3(0.0);
        wreck.angular_velocity_body_rad_s = glm::dvec3(0.0);
        wreck.throttle = 0.0;
        wreck.load_factor = 0.0;
        simulation_.reset(wreck);
    }
}

std::optional<CrashCause> Flight::judge_step(const simulation::SurfaceQuery& ground,
                                             const world::FieldFrame* deck) {
    const simulation::AircraftState& before = simulation_.snapshot().previous;
    const simulation::AircraftState& now = simulation_.state();
    const simulation::GeodeticPosition position = simulation::geodetic_from_ecef(now.position_ecef_m);
    const simulation::SurfaceSample below = ground.sample(position);

    const bool on_deck = deck != nullptr && below.kind == simulation::SurfaceKind::kDeck;
    if (on_deck && wire_ == 0 && std::ranges::any_of(simulation_.events().events(), [](const auto& event) {
            return event.kind == simulation::SimulationEventKind::kCableCaught;
        })) {
        wire_ = wire_caught(*deck);
    }
    for (const simulation::SimulationEvent& event : simulation_.events().events()) {
        if (event.kind != simulation::SimulationEventKind::kSurfaceContact) {
            continue;
        }
        if (const auto cause = judge(touchdown_from(before, event.value, below), limits_)) {
            return cause;
        }
        if (airborne_s_ >= kFlownS) {
            const world::FieldFrame& strip = on_deck ? *deck : runway_;
            double offset = strip.position_to_local(now.position_ecef_m).x;
            if (below.kind == simulation::SurfaceKind::kRunway &&
                std::abs(offset - start_.parallel_m) < std::abs(offset))
                offset -= start_.parallel_m;
            landing_ = Landing{event.value, offset, 0, on_deck, 0};
            landing_open_ = true;
        }
        if (landing_open_ && landing_) {
            Landing& landing = *landing_;
            landing.sink_m_s = std::max(landing.sink_m_s, event.value);
        }
    }
    if (landing_open_ && landing_) {
        Landing& landing = *landing_;
        if (landing.on_deck) {
            landing.wire = wire_;
            landing.score =
                pass_score(grade_pass(landing.wire, landing.sink_m_s, landing.centreline_offset_m));
        } else {
            landing.score = landing_score(landing.sink_m_s, landing.centreline_offset_m);
        }
    }
    airborne_s_ = now.on_ground ? 0.0 : airborne_s_ + simulation::kStepSeconds;
    if (airborne_s_ >= kFlownS) {
        has_flown_ = true;
        landing_open_ = false;
        if (now.cable_braking_m_s2 == 0.0) {
            wire_ = 0;
        }
    }

    const simulation::AircraftConfiguration& aircraft = simulation_.configuration();
    // The wheels reach origin_height_m below the origin. Half of that is only left if something else touches.
    if (position.height_m - below.height_m < aircraft.origin_height_m / 2.0) {
        return CrashCause::kAirframe;
    }
    if (now.on_ground) {
        const Touchdown attitude = touchdown_from(now, 0.0, below);
        if (std::abs(attitude.bank_rad) > 2.0 * limits_.bank_rad) {
            return CrashCause::kBank; // Tipping over on its wheels.
        }
    } else if (std::holds_alternative<simulation::PistonParameters>(aircraft.engine) &&
               (now.load_factor > kBreakingLoad * aircraft.response.max_g ||
                now.load_factor < kBreakingLoad * aircraft.response.min_g)) {
        return CrashCause::kOverstress;
    }
    return std::nullopt;
}

int Flight::wire_caught(const world::FieldFrame& deck) const {
    const simulation::AircraftState& now = simulation_.state();
    const auto& hook = simulation_.configuration().hook;
    if (!hook) {
        return 0;
    }
    const glm::dvec3 tip_ecef_m = now.position_ecef_m + now.ecef_from_body * hook->tip_body_m;
    // The frame has its origin in the middle of the landing area and -Z along it.
    return 1 + world::carrier::nearest_wire(world::carrier::landing_length_m() / 2.0 -
                                            deck.position_to_local(tip_ecef_m).z);
}

void Flight::restart() {
    simulation_.reset(start_.state);
    airborne_s_ = 0.0;
    has_flown_ = false;
    landing_open_ = false;
    wire_ = 0;
    crash_.reset();
    landing_.reset();
}

} // namespace circuit::game
