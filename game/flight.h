#pragma once

#include "engine/core/result.h"
#include "game/flight_rules.h"
#include "game/flight_start.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/geodesy.h"
#include "world/field_frame.h"

#include <optional>

namespace circuit::game {

struct Landing {
    double sink_m_s = 0.0;            ///< Of the hardest bounce.
    double centreline_offset_m = 0.0; ///< Where the wheels first touched.
    int score = 0;
    bool on_deck = false; ///< Of the ship.
    int wire = 0;         ///< There, the wire that caught the hook, 1 at the stern; 0 for none.
};

/// One attempt after another at flying one aircraft: the simulation, and what its events mean in the game.
class Flight {
public:
    /// `runway` is the frame of the runway's middle, with -Z along the runway.
    /// Fails for an aircraft without known touchdown limits.
    static core::Result<Flight> create(const simulation::AircraftConfiguration& aircraft,
                                       const FlightStart& start, const world::FieldFrame& runway);

    /// Advances one simulation step in standard air. After a crash nothing moves until restart().
    /// `deck` is where the landing area of the ship is, if there is one; landings on it are measured there.
    void step(const simulation::AircraftControls& controls, const simulation::SurfaceQuery& ground,
              const world::FieldFrame* deck = nullptr, const glm::dvec3& wind_ecef_m_s = glm::dvec3(0.0));

    /// Back to the start. The next flight does not depend on the last.
    void restart();
    /// The same from another start, on the same field.
    void restart(const FlightStart& start) {
        start_ = start;
        restart();
    }
    /// The runway where landings are measured from now on.
    void set_runway(const world::FieldFrame& runway) { runway_ = runway; }
    void update_stores(const simulation::AircraftConfiguration& c) {
        simulation_.update_stores(c.payload_mass_kg, c.aero.cd_zero, c.response.approach_m_s);
    }

    const simulation::AircraftSimulation& simulation() const { return simulation_; }
    const std::optional<CrashCause>& crash() const { return crash_; }
    /// Whether it was in the air for some seconds since the start.
    bool has_flown() const { return has_flown_; }
    /// The last landing of this flight.
    const std::optional<Landing>& landing() const { return landing_; }

private:
    int wire_caught(const world::FieldFrame& deck) const;
    Flight(const simulation::AircraftConfiguration& aircraft, const FlightStart& start,
           const world::FieldFrame& runway, const TouchdownLimits& limits)
        : start_(start), runway_(runway), limits_(limits), simulation_(aircraft, start.state) {}

    std::optional<CrashCause> judge_step(const simulation::SurfaceQuery& ground,
                                         const world::FieldFrame* deck);

    FlightStart start_;
    world::FieldFrame runway_;
    TouchdownLimits limits_;
    simulation::AircraftSimulation simulation_;
    double airborne_s_ = 0.0;
    bool has_flown_ = false;
    int wire_ = 0;              ///< Of the ship, holding the hook. It may catch before the wheels touch.
    bool landing_open_ = false; ///< Bounces still count towards landing_.
    std::optional<CrashCause> crash_;
    std::optional<Landing> landing_;
};

} // namespace circuit::game
