#include "aircraft/aircraft_definition.h"
#include "game/warnings.h"
#include "halden.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/rotation.h"
#include "simulation/standard_atmosphere.h"
#include "world/airfield.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <string>

using namespace circuit;

namespace {

simulation::AircraftConfiguration jet(const std::string& id) {
    return aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                 "assets/aircraft" / id / "aircraft.cfg")
        .value();
}

const world::FlatAirfieldSurface& ground() {
    static const world::FlatAirfieldSurface surface({0.0, -2.6, 0.0}, world::RunwayDefinition{});
    return surface;
}

constexpr double kHeightM = 3000.0;

struct Pull {
    double highest_alpha_deg = 0.0;
    double fastest_pitch_deg_s = 0.0;
    double end_speed_m_s = 0.0;
    double end_alpha_deg = 0.0;
    bool stall_warning = false;
    simulation::AircraftSimulation simulation;
};

/// Level at first, then the stick for some seconds.
Pull pull(const simulation::AircraftConfiguration& type, double speed_m_s, double throttle, double stick,
          double seconds, double release_s = 0.0) {
    const simulation::GeodeticPosition origin{0.3, 0.5, kHeightM};
    const simulation::LocalFrame frame(origin);
    simulation::AircraftState state;
    state.position_ecef_m = simulation::ecef_from_geodetic(origin);
    const double alpha = glm::radians(10.0);
    state.ecef_from_body = frame.ecef_from_local() * simulation::local_from_body(0.0, alpha, 0.0);
    state.angle_of_attack_rad = alpha;
    state.velocity_ecef_m_s = frame.vector_to_ecef({0.0, 0.0, -speed_m_s});
    state.gear_extension = 0.0;
    state.since_liftoff_s = 3.0;
    state.fuel_kg = 0.5 * type.fuel_capacity_kg;
    Pull result{.simulation = simulation::AircraftSimulation(type, state)};
    simulation::AircraftControls controls;
    controls.gear_down = false;
    controls.throttle = throttle;
    const int steps = static_cast<int>(std::lround((seconds + release_s) * 60.0));
    for (int i = 0; i < steps; ++i) {
        controls.pitch = i < seconds * 60.0 ? stick : 0.0;
        const auto& now = result.simulation.state();
        const double height_m = simulation::geodetic_from_ecef(now.position_ecef_m).height_m;
        result.simulation.step(controls, simulation::standard_atmosphere(height_m), ground());
        REQUIRE(std::isfinite(now.angle_of_attack_rad));
        result.highest_alpha_deg = std::max(result.highest_alpha_deg, glm::degrees(now.angle_of_attack_rad));
        result.fastest_pitch_deg_s =
            std::max(result.fastest_pitch_deg_s, glm::degrees(now.angular_velocity_body_rad_s.x));
        result.stall_warning =
            result.stall_warning ||
            game::warning(game::situation(result.simulation, ground(), true)) == game::Warning::kStall;
    }
    result.end_speed_m_s = glm::length(result.simulation.state().velocity_ecef_m_s);
    result.end_alpha_deg = glm::degrees(result.simulation.state().angle_of_attack_rad);
    return result;
}

} // namespace

TEST_CASE("Thrust vectoring holds the F-22A's nose far beyond the stall", "[vectoring]") {
    const auto raptor = jet("f22a");
    REQUIRE(raptor.vectoring);
    auto fixed = raptor;
    fixed.vectoring.reset();
    const Pull with = pull(raptor, 90.0, 1.0, 1.0, 4.0);
    const Pull without = pull(fixed, 90.0, 1.0, 1.0, 4.0);
    // The Air Force flies it beyond 60 degrees; the limiter stands there and softens over 5 degrees.
    CHECK(with.highest_alpha_deg > 52.0);
    CHECK(with.highest_alpha_deg < 62.0);
    CHECK_FALSE(with.stall_warning);
    CHECK(without.highest_alpha_deg < 36.0);
    CHECK(with.fastest_pitch_deg_s > 1.15 * without.fastest_pitch_deg_s);
    // The wing stands across the stream and brakes.
    CHECK(with.end_speed_m_s < without.end_speed_m_s - 5.0);
}

TEST_CASE("Thrust vectoring needs thrust, low speed and the gear up", "[vectoring]") {
    const auto raptor = jet("f22a");
    simulation::AircraftState state;
    state.fuel_kg = 4000.0;
    state.gear_extension = 0.0;
    state.throttle = 1.0;
    const auto authority = [&](double speed_m_s) {
        return simulation::vectoring_authority(raptor, state, 1.225, speed_m_s);
    };
    // 311,400 N x sin 20 degrees x 4.32 m = 460 kN m. Against it 0.25 q S c with S = 78.04 m2 and c = 5.75 m:
    // as much at 82 m/s, twice as much at 116 m/s.
    CHECK(authority(80.0) == 1.0);
    CHECK(authority(118.0) == 0.0);
    CHECK(authority(95.0) > authority(105.0));
    state.throttle = 0.0;
    CHECK(authority(60.0) == 0.0);
    state.throttle = 1.0;
    state.gear_extension = 1.0;
    CHECK(authority(60.0) == 0.0);
    state.gear_extension = 0.0;
    state.fuel_kg = 0.0;
    CHECK(authority(60.0) == 0.0);

    CHECK(pull(raptor, 90.0, 0.0, 1.0, 4.0).highest_alpha_deg < 36.0);
    CHECK(pull(raptor, 180.0, 1.0, 1.0, 2.0).highest_alpha_deg < 36.0);
}

TEST_CASE("The nose comes down when the stick is let go", "[vectoring]") {
    const Pull released = pull(jet("f22a"), 90.0, 1.0, 1.0, 3.0, 4.0);
    CHECK(released.highest_alpha_deg > 45.0);
    CHECK(released.end_alpha_deg < 32.0);
}

TEST_CASE("Only the F-22A turns its thrust", "[vectoring]") {
    for (const char* const id : {"f16c", "f18c", "f35a", "f15e", "c172s", "da40ng"}) {
        CAPTURE(id);
        const auto type = jet(id);
        CHECK_FALSE(type.vectoring);
        simulation::AircraftState state;
        state.fuel_kg = 1000.0;
        state.gear_extension = 0.0;
        state.throttle = 1.0;
        CHECK(simulation::vectoring_authority(type, state, 1.225, 60.0) == 0.0);
    }
}
