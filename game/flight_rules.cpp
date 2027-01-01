// After sim.rs of the Rust simulator; docs/reference/GAMEPLAY.md and
// docs/migration/FLIGHT_MODEL_REFERENCE.md, "Touchdown". The tests of nose-up attitude and drift are new
// (defect P04).
#include "game/flight_rules.h"

#include "simulation/geodesy.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::game {
namespace {

constexpr double kFeetPerMinute = 0.3048 / 60.0; ///< In m/s.
/// Slower than this, bouncing over grass is taxiing and not a landing beside the runway. A choice.
constexpr double kTaxiSpeedM_s = 20.0;
/// Drift that shears the tyres off instead of scrubbing them. A choice: twice the crab of a 20 knot crosswind
/// at 135 knots.
constexpr double kDriftLimitRad = glm::radians(17.0);
/// The attitude for liftoff leaves this much room before the tail strikes: 15 degrees for the F-16.
constexpr double kTailRoomRad = glm::radians(2.0);

} // namespace

core::Result<TouchdownLimits> touchdown_limits(const simulation::AircraftConfiguration& aircraft) {
    struct Row {
        std::string_view id;
        double sink_ft_min, bank_deg, nose_down_deg;
    };
    // Transcribed from the old simulator, but for the sink of the F/A-18C: 24 ft/s, which its gear is built
    // for because nobody flares over a deck. docs/reference/AIRCRAFT_CARRIER.md.
    constexpr Row kRows[] = {{"f16c", 800.0, 12.0, 4.0},  {"f22a", 800.0, 12.0, 4.0}, // As for the F-16C.
                             {"f35a", 800.0, 12.0, 4.0},                              // As well.
                             {"f18c", 1440.0, 12.0, 4.0}, {"f15e", 900.0, 12.0, 4.0},
                             {"c172s", 700.0, 10.0, 3.0}, {"da40ng", 700.0, 10.0, 3.0}};
    const auto* row = std::ranges::find(kRows, std::string_view(aircraft.id), &Row::id);
    if (row == std::end(kRows)) {
        return core::Error{std::format("No touchdown limits are known for '{}'", aircraft.id)};
    }
    return TouchdownLimits{row->sink_ft_min * kFeetPerMinute, glm::radians(row->bank_deg),
                           glm::radians(row->nose_down_deg), aircraft.gear.max_pitch_rad + kTailRoomRad,
                           kDriftLimitRad};
}

std::string_view describe(CrashCause cause) {
    switch (cause) {
    case CrashCause::kGearNotDown:
        return "The landing gear was not down";
    case CrashCause::kNotARunway:
        return "That was not a runway";
    case CrashCause::kSink:
        return "Too hard: raise the nose and add power before touching down";
    case CrashCause::kBank:
        return "A wing hit the ground: level the wings before touching down";
    case CrashCause::kNoseLow:
        return "The nose wheel hit first: raise the nose before touching down";
    case CrashCause::kTailStrike:
        return "The tail hit the ground: the nose was too high";
    case CrashCause::kDrift:
        return "Sideways: point the nose along the runway before touching down";
    case CrashCause::kAirframe:
        return "The aircraft hit the ground";
    case CrashCause::kOverstress:
        return "The wings broke: pull and push more gently at speed";
    }
    return "Crashed";
}

Touchdown touchdown_from(const simulation::AircraftState& before, double sink_m_s,
                         const simulation::SurfaceSample& ground) {
    // Against the ground, not the horizon: on a slope that is what wheels and wingtips feel.
    const glm::dvec3& up = ground.normal_ecef;
    const glm::dvec3 nose = before.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0);
    const glm::dvec3 right = before.ecef_from_body * glm::dvec3(1.0, 0.0, 0.0);
    const glm::dvec3 roof = before.ecef_from_body * glm::dvec3(0.0, 1.0, 0.0);
    const glm::dvec3 heading = nose - up * glm::dot(nose, up);
    const glm::dvec3 over_ground = before.velocity_ecef_m_s - ground.velocity_ecef_m_s;
    const glm::dvec3 track = over_ground - up * glm::dot(over_ground, up);

    Touchdown touchdown;
    touchdown.sink_m_s = sink_m_s;
    touchdown.pitch_rad = std::asin(std::clamp(glm::dot(nose, up), -1.0, 1.0));
    touchdown.bank_rad = std::atan2(-glm::dot(right, up), glm::dot(roof, up));
    touchdown.ground_speed_m_s = glm::length(track);
    // Without speed there is no direction to drift in.
    if (touchdown.ground_speed_m_s > 1.0 && glm::length(heading) > 1e-6) {
        touchdown.drift_rad = std::atan2(glm::length(glm::cross(heading, track)), glm::dot(heading, track));
    }
    touchdown.gear_down = before.gear_extension == 1.0;
    touchdown.surface = ground.kind;
    return touchdown;
}

std::optional<CrashCause> judge(const Touchdown& touchdown, const TouchdownLimits& limits) {
    if (!touchdown.gear_down) {
        return CrashCause::kGearNotDown;
    }
    if (touchdown.surface == simulation::SurfaceKind::kWater ||
        (touchdown.surface != simulation::SurfaceKind::kRunway &&
         touchdown.surface != simulation::SurfaceKind::kDeck && touchdown.ground_speed_m_s > kTaxiSpeedM_s)) {
        return CrashCause::kNotARunway;
    }
    if (touchdown.sink_m_s > limits.sink_m_s) {
        return CrashCause::kSink;
    }
    if (std::abs(touchdown.bank_rad) > limits.bank_rad) {
        return CrashCause::kBank;
    }
    if (touchdown.pitch_rad < -limits.nose_down_rad) {
        return CrashCause::kNoseLow;
    }
    if (touchdown.pitch_rad > limits.nose_up_rad) {
        return CrashCause::kTailStrike;
    }
    if (touchdown.ground_speed_m_s > kTaxiSpeedM_s && touchdown.drift_rad > limits.drift_rad) {
        return CrashCause::kDrift;
    }
    return std::nullopt;
}

int landing_score(double sink_m_s, double centreline_offset_m) {
    const double score = 1000.0 - 0.9 * sink_m_s / kFeetPerMinute - 9.0 * std::abs(centreline_offset_m);
    return static_cast<int>(std::lround(std::max(score, 0.0)));
}

PassGrade grade_pass(int wire, double sink_m_s, double centreline_offset_m) {
    if (wire == 0) {
        return PassGrade::kBolter;
    }
    struct Row {
        PassGrade grade;
        int first_wire, last_wire;
        double least_sink_m_s, most_sink_m_s, offset_m;
    };
    // Estimated. The glide slope ends at the third wire with a sink of 3 to 4 m/s, depending on the weight.
    constexpr Row kRows[] = {{PassGrade::kPerfect, 3, 3, 2.5, 4.5, 1.0},
                             {PassGrade::kOk, 2, 3, 2.0, 5.5, 2.5},
                             {PassGrade::kFair, 2, 4, 1.0, 6.5, 5.0}};
    const auto* row = std::ranges::find_if(kRows, [&](const Row& limits) {
        return wire >= limits.first_wire && wire <= limits.last_wire && sink_m_s >= limits.least_sink_m_s &&
               sink_m_s <= limits.most_sink_m_s && std::abs(centreline_offset_m) <= limits.offset_m;
    });
    return row == std::end(kRows) ? PassGrade::kNoGrade : row->grade;
}

std::string_view name_of(PassGrade grade) {
    switch (grade) {
    case PassGrade::kPerfect:
        return "PERFECT";
    case PassGrade::kOk:
        return "OK";
    case PassGrade::kFair:
        return "FAIR";
    case PassGrade::kBolter:
        return "BOLTER";
    case PassGrade::kNoGrade:
        return "NO GRADE";
    }
    return "";
}

int pass_score(PassGrade grade) {
    // 200 for each of the Navy's points: 5, 4, 3, 2.5 and 2.
    switch (grade) {
    case PassGrade::kPerfect:
        return 1000;
    case PassGrade::kOk:
        return 800;
    case PassGrade::kFair:
        return 600;
    case PassGrade::kBolter:
        return 500;
    case PassGrade::kNoGrade:
        return 400;
    }
    return 0;
}

std::string_view landing_quality(double sink_m_s) {
    const double feet_per_minute = sink_m_s / kFeetPerMinute;
    if (feet_per_minute < 250.0) {
        return "butter-smooth";
    }
    if (feet_per_minute < 500.0) {
        return "smooth";
    }
    return feet_per_minute < 750.0 ? "firm" : "hard but safe";
}

} // namespace circuit::game
