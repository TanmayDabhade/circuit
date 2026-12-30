#include "simulation/propulsion.h"
#include <algorithm>
#include <cmath>
#include <variant>

namespace circuit::simulation {

double mass_kg(const AircraftConfiguration& c, const AircraftState& s) {
    return c.empty_mass_kg + c.payload_mass_kg + s.fuel_kg;
}

// flight.rs throttle_split, thrust and fuel_flow at 42b3ad2.
EngineOutput engine_output(const AircraftConfiguration& c, double throttle, double density_kg_m3,
                           double speed_m_s) {
    const double sigma = std::max(0.0, density_kg_m3 / 1.225);
    if (const auto* jet = std::get_if<JetParameters>(&c.engine)) {
        const bool has_burner = jet->wet_thrust_n > 0;
        const double dry = has_burner ? std::min(throttle / 0.9, 1.0) : throttle;
        const double burner = has_burner ? std::max((throttle - 0.9) / 0.1, 0.0) : 0.0;
        const double dry_n = dry * jet->dry_thrust_n;
        const double additional_n = burner * (jet->wet_thrust_n - jet->dry_thrust_n);
        const double lapse = std::pow(sigma, 0.7);
        // P03: wet TSFC applies only to the additional thrust above military power.
        return {(dry_n + additional_n) * lapse,
                (dry_n * jet->dry_tsfc_kg_per_n_s + additional_n * jet->wet_tsfc_kg_per_n_s) * lapse};
    }
    const auto& piston = std::get<PistonParameters>(c.engine);
    const double power_fraction = throttle * std::max((sigma - 0.12) / 0.88, 0.0);
    // Reference shaft speed approximates the governor. See docs/reference/PROPELLER.md.
    double efficiency = piston.efficiency;
    if (piston.reference_rpm > 0 && piston.propeller_diameter_m > 0) {
        const double advance = speed_m_s * 60 / (piston.reference_rpm * piston.propeller_diameter_m);
        efficiency = std::lerp(piston.climb_efficiency, piston.efficiency,
                               std::clamp((advance - 0.55) / 0.4, 0.0, 1.0));
    }
    const double thrust_n =
        std::min(piston.static_thrust_n, efficiency * piston.power_w / std::max(1.0, speed_m_s));
    return {power_fraction * thrust_n, power_fraction * piston.power_w * piston.bsfc_kg_per_j};
}

double burn_fuel(AircraftState& state, EngineOutput output, double dt_s) {
    const double demand_kg = output.flow_kg_s * dt_s;
    if (state.fuel_kg <= 0 || demand_kg <= 0)
        return 0;
    const double used_kg = std::min(demand_kg, state.fuel_kg);
    state.fuel_kg -= used_kg;
    return output.thrust_n * (used_kg / demand_kg);
}

} // namespace circuit::simulation
