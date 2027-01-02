#pragma once

#include "engine/core/mesh_data.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_readings.h"

#include <cstddef>
#include <cstdint>
#include <glm/mat4x4.hpp>
#include <optional>
#include <string_view>
#include <vector>

namespace circuit::game {

struct CockpitDesign;

// The solid cockpit, without graphics. All meshes are in body axes, in metres, for shaders/cockpit.mat. The
// functions without a design are for the F-16C.

/// Everything that never moves: tub, seat, consoles, panels and their lettering.
core::MeshData cockpit_structure();

/// Where the switches, knobs and buttons are: how often each was clicked, in the order of the design's items,
/// and which one is held down.
struct SwitchPositions {
    std::vector<int> clicks;
    std::optional<std::size_t> held;
};
SwitchPositions untouched(const CockpitDesign& design);
core::MeshData cockpit_switches(const CockpitDesign& design, const SwitchPositions& positions);
/// 1 up, 0 centre, -1 down. Each click goes to the other end.
int toggle_position(const CockpitItem& toggle, int clicks);
/// The switch of the arresting hook: the one beside its name.
std::optional<std::size_t> hook_switch(const CockpitDesign& design);
/// The switch, knob or handle nearest to a word on its panel.
std::optional<std::size_t> switch_beside(const CockpitDesign& design, std::string_view label);
/// Those of CockpitDesign::labels.
struct WorkingSwitches {
    std::optional<std::size_t> engine;
    std::optional<std::size_t> parking_brake;
    std::optional<std::size_t> panel_lights;
    std::optional<std::size_t> flaps;
};
WorkingSwitches working_switches(const CockpitDesign& design);
/// How bright a knob for the lighting of the panels makes their letters, after so many clicks; 1 at first.
double panel_light(int clicks);

/// What moves with the aircraft and the controls. Everything is modelled at rest: stick and pedals neutral,
/// throttle in the middle, gear handle down, instruments at zero.
enum class CockpitPart : std::uint8_t {
    kStick,
    kThrottle,
    kGearHandle,
    kGearHandleLight, ///< Lit while the gear moves.
    kGearLights,      ///< Three green ones: down and locked.
    kPedalLeft,
    kPedalRight,
    kAttitudeBall,
    kStandbyBall,
    kCompassCard, ///< Of the horizontal situation indicator.
    kMagneticCompass,
    kIndexerHigh, ///< Angle of attack lights beside the head-up display.
    kIndexerOnSpeed,
    kIndexerLow,
    kNoseWheelLight,
    kAirspeedNeedle,
    kAltimeterNeedle,
    kOilNeedle,
    kNozzleNeedle,
    kRpmNeedle,
    kTemperatureNeedle,
    kFuelNeedle,
    kHydraulicNeedleA,
    kHydraulicNeedleB,
    kEpuFuelNeedle,
    kCabinNeedle,
    kSpeedBrakeOpen, ///< The dots that its indicator shows while it is not shut.
    kHookLight,      ///< Lit unless the arresting hook is up.
    kHourHand,
    kMinuteHand,
    kCount
};
inline constexpr std::size_t kCockpitPartCount = static_cast<std::size_t>(CockpitPart::kCount);

core::MeshData cockpit_part(CockpitPart part);

struct PartPose {
    glm::dmat4 motion{1.0}; ///< From rest, in body axes.
    bool visible = true;
};
/// `local_time_h` is for the clock.
PartPose cockpit_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h);

/// The scale of a round instrument: degrees clockwise from the top.
double needle_angle_deg(CockpitPart needle, double value);

/// What a click meets.
struct CockpitTarget {
    bool gear_handle = false;
    std::size_t item = 0; ///< In the items of the design, unless it is the gear handle.
};
/// The first control along a ray in body axes. `direction` has unit length.
std::optional<CockpitTarget> cockpit_target(const CockpitDesign& design, const glm::dvec3& eye_m,
                                            const glm::dvec3& direction, double gear_handle);

} // namespace circuit::game
