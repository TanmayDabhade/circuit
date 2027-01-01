#pragma once

#include "engine/core/image.h"
#include "engine/core/mesh_data.h"
#include "game/cockpit_design.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_readings.h"

#include <array>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <span>
#include <string_view>
#include <vector>

namespace circuit::game {

// Colour displays of cockpits without round instruments. Any display can show any page. The pages are
// Circuit's own: they show what the simulation knows, in the manner of such displays, and copy no real
// aircraft's symbols.

enum class GlassPage : std::uint8_t {
    kAttitude,
    kSituation,
    kStores,
    kEngines,
    kFuel,
    // Of small displays only.
    kCautions,
    kRadios,
    kEngineFuel, ///< Both engines, fuel and the clock in digits.
    kStandby,    ///< Airspeed, attitude and altitude as round instruments. Three times as wide as high.
    // One round instrument each, on a square display.
    kAttitudeDial,
    kRadarWarningDial, ///< Rings only: nothing is simulated behind it.
    kAirspeedDial,
    kAltitudeDial,
    kClimbDial,
    kAngleOfAttackDial, ///< In units as those of the F-15: ten more than degrees, which is estimated.
    kCabinDial,
    kClockDial,
    kFuelDial,     ///< Thousands of pounds up to what fits inside an F-15E, and all of it in digits.
    kEngineDigits, ///< Both engines.
    // Of a display that is divided into parts.
    kStatusStrip, ///< The most important of everything, along the upper edge.
    kFlightControls,
    kNavigation,
    kSmallAttitude,
    kSmallEngine,
    kSmallStores,
    kSmallFuel,
};
/// Those that the keys under a display choose, with the word on the key.
inline constexpr std::array<std::string_view, 5> kPageKeys{"ATT", "SIT", "SMS", "ENG", "FUEL"};

struct GlassDisplay {
    Surface surface;
    glm::dvec2 middle_mm;
    glm::dvec2 size_mm;
    glm::uvec2 sheet_from; ///< Its place on the picture that all displays share.
    glm::uvec2 sheet_size;
    GlassPage first_page;
    bool has_keys;       ///< Twenty keys around it.
    bool framed = false; ///< A thin line around it: it is a part of a larger display.
};

/// The frame of a display with its keys, five on each side. Those below choose the page and are added to
/// `page_keys`.
void add_bezel(const GlassDisplay& display, std::size_t number, std::vector<CockpitItem>& items,
               std::vector<PageKey>& page_keys);

core::MeshData glass_faces(std::span<const GlassDisplay> displays, glm::uvec2 sheet_px,
                           glm::dmat4 (*body_from_surface)(Surface));
/// `pages` are GlassPage numbers, one for each display.
core::Image glass_pictures(std::span<const GlassDisplay> displays, glm::uvec2 sheet_px, int engines,
                           const CockpitReadings& readings, double local_time_h, std::span<const int> pages);

} // namespace circuit::game
