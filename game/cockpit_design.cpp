#include "game/cockpit_design.h"

#include "game/cockpit_displays.h"
#include "game/cockpit_panels.h"

#include <array>

namespace circuit::game {

const CockpitDesign& cockpit_design(std::string_view aircraft_id) {
    if (aircraft_id == "f22a") {
        return f22a_cockpit();
    }
    if (aircraft_id == "f18c") {
        return f18c_cockpit();
    }
    if (aircraft_id == "f15e") {
        return f15e_cockpit();
    }
    return aircraft_id == "f35a" ? f35a_cockpit() : f16c_cockpit();
}

const CockpitDesign& f16c_cockpit() {
    static const std::array<CockpitPart, kCockpitPartCount> all = [] {
        std::array<CockpitPart, kCockpitPartCount> parts{};
        for (std::size_t i = 0; i < parts.size(); ++i) {
            parts.at(i) = static_cast<CockpitPart>(i);
        }
        return parts;
    }();
    static const CockpitDesign design{
        .eye_body_m = kPilotEyeBodyM,
        .hud = hud_glass(),
        .items = cockpit_items(),
        .body_from_surface = body_from_surface,
        .body_from_gear_hinge = f16c_gear_hinge(),
        .parts = all,
        .structure = cockpit_structure,
        .part = cockpit_part,
        .part_pose = cockpit_part_pose,
        .display_faces = cockpit_display_faces,
        .displays = [](const CockpitReadings& readings, double local_time_h,
                       std::span<const int>) { return cockpit_displays(readings, local_time_h); },
        .labels = {.engine = "START 2", .parking_brake = "ANTI-SKID", .panel_lights = "PRIMARY"},
    };
    return design;
}

} // namespace circuit::game
