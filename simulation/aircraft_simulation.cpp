#include "simulation/aircraft_simulation.h"

#include "simulation/aerodynamics.h"
#include "simulation/catapult.h"
#include "simulation/geodesy.h"
#include "simulation/propulsion.h"
#include "simulation/rotation.h"
#include "simulation/surface_sweep.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <utility>

namespace circuit::simulation {
namespace {

/// Highest edge of a cable on its supports, 5.5 in: docs/reference/AIRCRAFT_CARRIER.md.
constexpr double kCableHeightM = 5.5 * 0.0254;
constexpr double kCableLetsGoM_s = 0.5;

/// From standstill to idle and back. Estimated: real jets take half a minute to a minute, and longer to stop.
constexpr double kEngineStartS = 30.0;
constexpr double kEngineStopS = 20.0;

double approach(double current, double target, double full_travel_s) {
    if (full_travel_s <= 0.0) {
        return target;
    }
    const double change = kStepSeconds / full_travel_s;
    return current + std::clamp(target - current, -change, change);
}

// Follow the reference rotation schedule using forward airspeed and the current wing loading.
// Counter the main wheels' restoring moment as the elevator unloads the nose strut.
void rotate_on_runway(const AircraftConfiguration& c, AircraftState& s, const EnvironmentState& air,
                      const glm::dvec3& acceleration, const glm::dvec3& up, double mass) {
    if (!c.ground_rig || air.air_density_kg_m3 <= 0 || c.gear.max_pitch_rad <= 0)
        return;
    const auto forward = s.ecef_from_body * glm::dvec3(0, 0, -1);
    const double speed = glm::dot(forward, s.velocity_ecef_m_s - air.wind_ecef_m_s);
    const auto curve = lift_curve(c, s);
    const double cl = lift_coefficient(c.aero, curve, c.gear.max_pitch_rad);
    if (cl <= 0 || curve.peak <= 0)
        return;
    const double loading = 2 * mass * kStandardGravityM_s2 / (air.air_density_kg_m3 * c.aero.area_m2);
    const double rotation = std::max(1.1 * std::sqrt(loading / curve.peak), 0.95 * std::sqrt(loading / cl));
    if (speed < 0.85 * rotation)
        return;

    const double pitch = std::asin(std::clamp(glm::dot(forward, up), -1.0, 1.0));
    const double command = std::clamp(s.elevator, 0.0, 1.0);
    const double target = std::clamp(3 * (c.gear.max_pitch_rad * command - pitch), -0.09, 0.14 * command);
    const auto& rig = *c.ground_rig;
    const double main_load = mass * std::max(0.0, -glm::dot(acceleration, up));
    const double balance = main_load * rig.struts[1].arm_body_m.z / rig.inertia_kg_m2.x;
    auto& rate = s.angular_velocity_body_rad_s.x;
    const double authority = std::clamp(10 * command, 0.0, 1.0);
    rate += kStepSeconds * (authority * balance + 3 * (target - rate));
}

// Fin and rudder on the runway: the yaw response of flight.rs step_air, as a moment that grows with dynamic
// pressure. Without it nothing holds the nose straight once the brakes have moved the weight onto the nose
// wheel.
void steer_by_air_on_runway(const AircraftConfiguration& c, AircraftState& s, const EnvironmentState& air,
                            double speed_m_s) {
    if (!c.ground_rig || c.response.reference_m_s <= 0)
        return;
    const double ratio = std::min(speed_m_s / c.response.reference_m_s, 1.5);
    const double pressure = ratio * ratio * air.air_density_kg_m3 / 1.225;
    const double yaw = (s.rudder * c.response.yaw_rad_s + 2.2 * s.sideslip_rad) * ratio;
    auto& rate = s.angular_velocity_body_rad_s.y;
    rate += kStepSeconds * 4 * pressure * (-yaw - rate);
}

// The wheel follows the pedals on the ground. In the air and on a catapult it is held straight.
void turn_nose_wheel(const GroundRig& rig, AircraftState& s, double yaw, const SurfaceQuery& surface) {
    double target = 0;
    if (s.on_ground && s.catapult == CatapultPhase::kFree) {
        const auto ground = surface.sample(geodetic_from_ecef(s.position_ecef_m));
        target = yaw * nose_wheel_limit_rad(rig, glm::length(s.velocity_ecef_m_s - ground.velocity_ecef_m_s));
    }
    if (rig.steer_until_m_s > 0) {         // Hydraulic.
        constexpr double kTurnRad_s = 1.0; // Estimated.
        const double most = kTurnRad_s * kStepSeconds;
        target = s.nose_wheel_rad + std::clamp(target - s.nose_wheel_rad, -most, most);
    }
    s.nose_wheel_rad = target;
}

glm::dvec3 hook_end_m(const HookParameters& hook, const AircraftState& s) {
    return s.position_ecef_m + s.ecef_from_body * hook.tip_body_m;
}

/// Whether the end of the hook moved over the cable between two states, one step apart.
bool crossed_cable(const HookParameters& hook, const AircraftState& before, const AircraftState& after,
                   const ArrestingCable& cable) {
    const glm::dvec3 from = hook_end_m(hook, before) - cable.from_ecef_m;
    // The cable was asked for where it is at the start of the step, and has moved on since.
    const glm::dvec3 to =
        hook_end_m(hook, after) - cable.from_ecef_m - cable.velocity_ecef_m_s * kStepSeconds;
    const glm::dvec3 along = cable.to_ecef_m - cable.from_ecef_m;
    const glm::dvec3 across = glm::cross(glm::normalize(cable.from_ecef_m), along);
    const double side_before = glm::dot(from, across);
    const double side_after = glm::dot(to, across);
    if ((side_before < 0.0) == (side_after < 0.0))
        return false;
    const double part = side_before / (side_before - side_after);
    const double place = glm::dot(glm::mix(from, to, part), along) / glm::dot(along, along);
    return place >= 0.0 && place <= 1.0;
}

void advance_pose(AircraftState& state, double dt) {
    state.position_ecef_m += state.velocity_ecef_m_s * dt;

    const double rate = glm::length(state.angular_velocity_body_rad_s);
    if (rate > 0.0) {
        // The rate is in body axes, so the increment multiplies on the right.
        const glm::dquat increment = glm::angleAxis(rate * dt, state.angular_velocity_body_rad_s / rate);
        state.ecef_from_body = glm::normalize(state.ecef_from_body * increment);
    }
}

struct WheelHit {
    double fraction;
    double closing;
};

std::optional<WheelHit> first_wheel_hit(const GroundRig& rig, const AircraftState& start,
                                        const AircraftState& end, const SurfaceQuery& surface) {
    std::optional<WheelHit> first;
    for (const auto& leg : rig.struts) {
        const auto arm = rig.centre_from_origin_body_m + leg.arm_body_m;
        const auto from = start.position_ecef_m + start.ecef_from_body * arm;
        const auto to = end.position_ecef_m + end.ecef_from_body * arm;
        const auto hit = sweep_surface(surface, from, to, 0);
        if (hit && (!first || hit->fraction < first->fraction)) {
            const double closing = -glm::dot((to - from) / kStepSeconds - hit->surface.velocity_ecef_m_s,
                                             hit->surface.normal_ecef);
            if (closing > 0 || hit->fraction > 0)
                first = WheelHit{hit->fraction, std::max(0.0, closing)};
        }
    }
    return first;
}

} // namespace

AircraftSimulation::AircraftSimulation(AircraftConfiguration configuration,
                                       const AircraftState& initial_state)
    : configuration_(std::move(configuration)) {
    reset(initial_state);
}

void AircraftSimulation::reset(const AircraftState& state) {
    snapshot_.current = state;
    snapshot_.current.ecef_from_body = glm::normalize(state.ecef_from_body);
    snapshot_.previous = snapshot_.current;
    events_.clear();
}

void AircraftSimulation::step(const AircraftControls& controls, const EnvironmentState& environment,
                              const SurfaceQuery& surface) {
    snapshot_.previous = snapshot_.current;
    ++snapshot_.clock.tick;
    events_.clear();

    AircraftState& state = snapshot_.current;
    const auto command = sanitized(controls);
    move_actuators(state, command);
    const double speed_m_s = glm::length(state.velocity_ecef_m_s - environment.wind_ecef_m_s);
    move_flaps(configuration_, state, command.flap_setting, speed_m_s, kStepSeconds);
    const auto engine =
        engine_output(configuration_, state.throttle, environment.air_density_kg_m3, speed_m_s);
    const double thrust_n = burn_fuel(state, engine, kStepSeconds);
    state.wheels = {};
    const bool wheeled = configuration_.ground_rig && state.gear_extension == 1.0;
    if (configuration_.ground_rig) {
        turn_nose_wheel(*configuration_.ground_rig, state, command.yaw, surface);
    }
    if (state.on_ground && !wheeled) {
        return; // Retain the contact stop for bodies without deployed wheels.
    }

    const LocalFrame below(geodetic_from_ecef(state.position_ecef_m));
    const glm::dvec3 gravity_ecef = below.vector_to_ecef({0.0, -kStandardGravityM_s2, 0.0});

    glm::dvec3 acceleration = gravity_ecef;
    // A zero-area test body retains the analytical free-fall solution.
    if (configuration_.aero.area_m2 > 0) {
        const double total_kg = mass_kg(configuration_, state);
        const auto loads = air_loads(configuration_, state, environment, total_kg, kStandardGravityM_s2);
        const auto applied =
            loads.acceleration_m_s2 + state.ecef_from_body * glm::dvec3(0, 0, -thrust_n / total_kg);
        acceleration += applied;
        state.load_factor =
            glm::dot(applied, state.ecef_from_body * glm::dvec3(0, 1, 0)) / kStandardGravityM_s2;
        if (state.on_ground) {
            if (state.catapult == CatapultPhase::kFree) { // The launch bar holds the nose down.
                rotate_on_runway(configuration_, state, environment, acceleration,
                                 -gravity_ecef / kStandardGravityM_s2, total_kg);
            }
            steer_by_air_on_runway(configuration_, state, environment, loads.speed_m_s);
        } else {
            advance_rates(configuration_, state, environment, loads, acceleration,
                          -gravity_ecef / kStandardGravityM_s2, kStandardGravityM_s2,
                          1.0 / glm::length(state.position_ecef_m), kStepSeconds, state.since_liftoff_s);
        }
    }

    if (state.cable_braking_m_s2 > 0.0 && configuration_.hook) {
        const auto ground = surface.sample(geodetic_from_ecef(hook_end_m(*configuration_.hook, state)));
        const glm::dvec3 over_ground = state.velocity_ecef_m_s - ground.velocity_ecef_m_s;
        const double speed_over_ground_m_s = glm::length(over_ground);
        if (speed_over_ground_m_s < kCableLetsGoM_s || state.hook < 1.0) {
            state.cable_braking_m_s2 = 0.0;
        } else {
            acceleration -= over_ground / speed_over_ground_m_s * state.cable_braking_m_s2;
        }
    }

    if (wheeled && state.on_ground) {
        const CatapultPhase before = state.catapult;
        acceleration = pull_by_catapult(configuration_, state, command, environment, surface, acceleration);
        if (state.catapult == CatapultPhase::kStroke && before != CatapultPhase::kStroke) {
            events_.push({SimulationEventKind::kCatapultFired, snapshot_.clock.tick, state.catapult_end_m_s});
        } else if (before == CatapultPhase::kStroke && state.catapult == CatapultPhase::kFree) {
            const auto deck = surface.sample(geodetic_from_ecef(state.position_ecef_m));
            events_.push({SimulationEventKind::kCatapultLetGo, snapshot_.clock.tick,
                          glm::length(state.velocity_ecef_m_s - deck.velocity_ecef_m_s)});
        }
    } else {
        state.catapult = CatapultPhase::kFree;
    }

    // Semi-implicit Euler: velocity first, then position with the new velocity.
    state.velocity_ecef_m_s += acceleration * kStepSeconds;
    if (configuration_.aero.area_m2 <= 0)
        state.load_factor = 0;
    const bool grounded = state.on_ground;
    state.since_liftoff_s = grounded ? 0.0 : std::min(3.0, state.since_liftoff_s + kStepSeconds);
    double dt = kStepSeconds;
    if (wheeled) {
        if (!grounded) {
            auto predicted = state;
            advance_pose(predicted, dt);
            const auto hit = first_wheel_hit(*configuration_.ground_rig, state, predicted, surface);
            if (!hit) {
                state = predicted;
                catch_cable(state, surface);
                return;
            }
            advance_pose(state, dt * hit->fraction);
            dt *= 1 - hit->fraction;
            events_.push({SimulationEventKind::kSurfaceContact, snapshot_.clock.tick, hit->closing});
        }
        // Keep a finite impulse interval for a contact exactly at the tick boundary.
        const auto free_velocity = state.velocity_ecef_m_s;
        const auto reaction =
            resolve_ground_reaction(*configuration_.ground_rig, state, mass_kg(configuration_, state),
                                    command, surface, std::max(dt, 1e-6));
        for (std::size_t i = 0; i < state.wheels.size(); ++i) {
            state.wheels[i] = {reaction.support[i].compression_m, reaction.support[i].normal_n,
                               reaction.tires[i].slip_m_s};
        }
        // Include the wheel impulse averaged over the complete tick in the accelerometer reading.
        state.load_factor +=
            glm::dot(state.velocity_ecef_m_s - free_velocity, state.ecef_from_body * glm::dvec3(0, 1, 0)) /
            (kStepSeconds * kStandardGravityM_s2);
        state.on_ground = reaction.supported;
        if (grounded && !state.on_ground)
            events_.push({SimulationEventKind::kLiftoff, snapshot_.clock.tick, 0});
    }
    advance_pose(state, dt);
    catch_cable(state, surface);
    if (!wheeled)
        resolve_ground_contact(state, surface);
}

void AircraftSimulation::catch_cable(AircraftState& state, const SurfaceQuery& surface) {
    const auto& hook = configuration_.hook;
    if (!hook || state.hook < 1.0 || state.cable_braking_m_s2 > 0.0) {
        return;
    }
    const GeodeticPosition end = geodetic_from_ecef(hook_end_m(*hook, state));
    const auto cable = surface.arresting_cable(end);
    if (!cable || !crossed_cable(*hook, snapshot_.previous, state, *cable)) {
        return;
    }
    // With the nose up the hook is the lowest part, and reaches the ground before the wheels do.
    if (!state.on_ground && end.height_m - surface.sample(end).height_m > kCableHeightM) {
        return;
    }
    const double speed_m_s = glm::length(state.velocity_ecef_m_s - cable->velocity_ecef_m_s);
    if (speed_m_s > kCableLetsGoM_s) {
        // The brake of the cable is set so that every aircraft stops after the same distance.
        state.cable_braking_m_s2 = speed_m_s * speed_m_s / (2.0 * cable->runout_m);
        events_.push({SimulationEventKind::kCableCaught, snapshot_.clock.tick, speed_m_s});
    }
}

void AircraftSimulation::move_actuators(AircraftState& state, const AircraftControls& controls) {
    const double travel_s = configuration_.surface_travel_time_s;
    state.elevator = approach(state.elevator, controls.pitch, travel_s);
    state.aileron = approach(state.aileron, controls.roll, travel_s);
    state.rudder = approach(state.rudder, controls.yaw, travel_s);
    const bool burns = controls.engine_on && state.fuel_kg > 0.0;
    state.engine_speed =
        approach(state.engine_speed, burns ? 1.0 : 0.0, burns ? kEngineStartS : kEngineStopS);
    state.throttle = state.engine_speed == 1.0 ? controls.throttle : 0.0;

    if (const auto& brake = configuration_.speed_brake) {
        const bool nose_wheel_down = state.on_ground && state.wheels[0].normal_n > 0.0;
        const double widest = state.gear_extension == 1.0 && !nose_wheel_down ? brake->gear_down_share : 1.0;
        state.speed_brake =
            approach(state.speed_brake, controls.speed_brake ? widest : 0.0, brake->travel_time_s);
    }
    if (const auto& hook = configuration_.hook) {
        state.hook = approach(state.hook, controls.hook_down ? 1.0 : 0.0, hook->travel_time_s);
    }

    // Weight on wheels holds the gear down, whatever the handle says.
    const bool extend = controls.gear_down || !configuration_.retractable_gear || state.on_ground;
    const double before = state.gear_extension;
    state.gear_extension = approach(before, extend ? 1.0 : 0.0, configuration_.gear_travel_time_s);
    if (state.gear_extension != before) {
        if (state.gear_extension == 1.0) {
            events_.push({SimulationEventKind::kGearDownLocked, snapshot_.clock.tick, 0.0});
        } else if (state.gear_extension == 0.0) {
            events_.push({SimulationEventKind::kGearUpLocked, snapshot_.clock.tick, 0.0});
        }
    }
}

void AircraftSimulation::resolve_ground_contact(AircraftState& state, const SurfaceQuery& surface) {
    const auto hit = sweep_surface(surface, snapshot_.previous.position_ecef_m, state.position_ecef_m,
                                   configuration_.origin_height_m);
    if (!hit)
        return;
    auto position = hit->position;
    const auto& ground = hit->surface;
    const double resting_height_m = ground.height_m + configuration_.origin_height_m;
    state.ecef_from_body =
        glm::normalize(glm::slerp(snapshot_.previous.ecef_from_body, state.ecef_from_body, hit->fraction));
    const double closing_speed_m_s = -glm::dot(state.velocity_ecef_m_s, ground.normal_ecef);
    events_.push(
        {SimulationEventKind::kSurfaceContact, snapshot_.clock.tick, std::max(closing_speed_m_s, 0.0)});

    position.height_m = resting_height_m;
    state.position_ecef_m = ecef_from_geodetic(position);
    state.velocity_ecef_m_s = ground.velocity_ecef_m_s;
    state.angular_velocity_body_rad_s = glm::dvec3(0.0);
    state.on_ground = true;
}

AircraftState parked_state(const AircraftConfiguration& configuration, const GeodeticPosition& position,
                           double heading_rad, const SurfaceQuery& surface) {
    GeodeticPosition origin = position;
    const SurfaceSample ground = surface.sample(position);
    origin.height_m = ground.height_m + configuration.origin_height_m;

    AircraftState state;
    state.position_ecef_m = ecef_from_geodetic(origin);
    state.ecef_from_body = LocalFrame(origin).ecef_from_local() * local_from_body(heading_rad, 0.0, 0.0);
    state.velocity_ecef_m_s = ground.velocity_ecef_m_s;
    state.fuel_kg = configuration.fuel_capacity_kg;
    state.on_ground = true;
    return state;
}

} // namespace circuit::simulation
