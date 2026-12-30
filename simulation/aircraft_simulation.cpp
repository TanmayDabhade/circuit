#include "simulation/aircraft_simulation.h"

#include "simulation/aerodynamics.h"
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

double approach(double current, double target, double full_travel_s) {
    if (full_travel_s <= 0.0) {
        return target;
    }
    const double change = kStepSeconds / full_travel_s;
    return current + std::clamp(target - current, -change, change);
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
    if (state.on_ground) {
        return; // The current step has no force that could move a parked aircraft.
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
        advance_rates(configuration_, state, environment, loads, acceleration,
                      -gravity_ecef / kStandardGravityM_s2, kStandardGravityM_s2,
                      1.0 / glm::length(state.position_ecef_m), kStepSeconds);
    }

    // Semi-implicit Euler: velocity first, then position with the new velocity.
    state.velocity_ecef_m_s += acceleration * kStepSeconds;
    state.position_ecef_m += state.velocity_ecef_m_s * kStepSeconds;

    const double rate = glm::length(state.angular_velocity_body_rad_s);
    if (rate > 0.0) {
        // The rate is in body axes, so the increment multiplies on the right.
        const glm::dquat increment =
            glm::angleAxis(rate * kStepSeconds, state.angular_velocity_body_rad_s / rate);
        state.ecef_from_body = glm::normalize(state.ecef_from_body * increment);
    }
    resolve_ground_contact(state, surface);
}

void AircraftSimulation::move_actuators(AircraftState& state, const AircraftControls& controls) {
    const double travel_s = configuration_.surface_travel_time_s;
    state.elevator = approach(state.elevator, controls.pitch, travel_s);
    state.aileron = approach(state.aileron, controls.roll, travel_s);
    state.rudder = approach(state.rudder, controls.yaw, travel_s);
    state.throttle = controls.throttle;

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
    state.velocity_ecef_m_s = glm::dvec3(0.0);
    state.angular_velocity_body_rad_s = glm::dvec3(0.0);
    state.on_ground = true;
}

AircraftState parked_state(const AircraftConfiguration& configuration, const GeodeticPosition& position,
                           double heading_rad, const SurfaceQuery& surface) {
    GeodeticPosition origin = position;
    origin.height_m = surface.sample(position).height_m + configuration.origin_height_m;

    AircraftState state;
    state.position_ecef_m = ecef_from_geodetic(origin);
    state.ecef_from_body = LocalFrame(origin).ecef_from_local() * local_from_body(heading_rad, 0.0, 0.0);
    state.fuel_kg = configuration.fuel_capacity_kg;
    state.on_ground = true;
    return state;
}

} // namespace circuit::simulation
