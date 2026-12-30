#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_state.h"
#include "simulation/surface_query.h"

#include <optional>
#include <string_view>

namespace circuit::game {

/// What the wheels take without breaking.
struct TouchdownLimits {
    double sink_m_s = 0.0;
    double bank_rad = 0.0;
    double nose_down_rad = 0.0;
    double nose_up_rad = 0.0; ///< Higher, and the tail strikes.
    double drift_rad = 0.0;   ///< Between where the nose points and where the aircraft goes.
};

/// Fails for an aircraft without known limits.
core::Result<TouchdownLimits> touchdown_limits(const simulation::AircraftConfiguration& aircraft);

enum class CrashCause {
    kGearNotDown,
    kNotARunway,
    kSink,
    kBank,
    kNoseLow,
    kTailStrike,
    kDrift,
    kAirframe,   ///< Something other than the wheels met the ground.
    kOverstress, ///< The wings broke.
};

/// What happened, in words for the player.
std::string_view describe(CrashCause cause);

/// One meeting of wheels and ground, as it was just before.
struct Touchdown {
    double sink_m_s = 0.0;
    double pitch_rad = 0.0; ///< Nose up positive.
    double bank_rad = 0.0;
    double drift_rad = 0.0;
    double ground_speed_m_s = 0.0;
    bool gear_down = true; ///< Down and locked.
    simulation::SurfaceKind surface = simulation::SurfaceKind::kRunway;
};

Touchdown touchdown_from(const simulation::AircraftState& before, double sink_m_s,
                         const simulation::SurfaceSample& ground);

/// Nothing if the aircraft survives. The first cause in the order of CrashCause otherwise.
std::optional<CrashCause> judge(const Touchdown& touchdown, const TouchdownLimits& limits);

/// 1,000 for perfection, less for sink and for distance from the centreline, never below 0.
int landing_score(double sink_m_s, double centreline_offset_m);
/// "butter-smooth", "smooth", "firm" or "hard but safe".
std::string_view landing_quality(double sink_m_s);

} // namespace circuit::game
