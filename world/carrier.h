#pragma once

#include "simulation/surface_query.h"
#include "world/field_frame.h"
#include "world/terrain_function.h"

#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <optional>
#include <span>

namespace circuit::world {

/// The shape of the ship, after the Nimitz class. Numbers and their sources:
/// docs/reference/AIRCRAFT_CARRIER.md.
///
/// Places on deck are metres to starboard (x) and forward of the stern (y). The ship's own axes are those of
/// a FieldFrame: +X to starboard, +Y up from the water, -Z ahead, with the origin amidships on the waterline.
namespace carrier {

using DeckPositionM = glm::dvec2;

inline constexpr double kLengthM = 1092 * 0.3048;
inline constexpr double kWaterlineLengthM = 1040 * 0.3048;
inline constexpr double kWaterlineBeamM = 134 * 0.3048;
inline constexpr double kDeckWidthM = 252 * 0.3048;
inline constexpr double kDeckHeightM = 60 * 0.3048;
inline constexpr double kDeckAngleDeg = 9.0; ///< The landing area points this far to port.
inline constexpr double kLandingWidthM = 80 * 0.3048;
inline constexpr int kWires = 4;
inline constexpr double kFirstWireM = 170 * 0.3048; ///< From the stern along the landing area.
inline constexpr double kWireSpacingM = 40 * 0.3048;
inline constexpr double kRunoutM = 344 * 0.3048;
inline constexpr double kGlideSlopeDeg = 3.5;
/// Where the hook should meet the deck: halfway between the second and the third wire.
inline constexpr double kTouchdownM = kFirstWireM + 1.5 * kWireSpacingM;
inline constexpr double kSpeedM_s = 25 * 1852.0 / 3600.0;

/// How far the deck reaches to port (negative) and to starboard. Nothing ahead of the bow or behind the
/// stern.
struct DeckEdges {
    double port_m = 0.0;
    double starboard_m = 0.0;
};
std::optional<DeckEdges> deck_edges(double forward_m);
bool on_deck(const DeckPositionM& place);

/// A point of the landing area: metres from the stern along its centreline, and to the right of it.
DeckPositionM from_landing_area(double along_m, double right_m = 0.0);
/// The wire nearest to there, from 0 at the stern.
int nearest_wire(double along_m);
/// The length of the landing area, to where its left edge leaves the deck.
double landing_length_m();

/// Two catapults over the bow, starboard first, and two over the landing area.
struct CatapultTrack {
    DeckPositionM from; ///< Where the shuttle waits for the nose wheel.
    DeckPositionM to;
};
inline constexpr double kStrokeM = 310 * 0.3048;
/// Of 80,000 lb at 140 knots.
inline constexpr double kCatapultEnergyJ =
    0.5 * 80'000 * 0.45359237 * (140 * 1852.0 / 3600.0) * (140 * 1852.0 / 3600.0);
std::span<const CatapultTrack> catapults();

/// The superstructure stands on starboard. Its boxes, from the deck up.
struct IslandBlock {
    DeckPositionM from;
    DeckPositionM to;
    double bottom_m; ///< Above the deck.
    double top_m;
};
std::span<const IslandBlock> island();

/// In the ship's axes.
glm::dvec3 ship_from_deck(const DeckPositionM& place, double above_deck_m = 0.0);

/// The optical landing system: cells above one another, each seen only from a narrow wedge, beside a row of
/// green lights. The cell a pilot sees is as high above or below that row as the eye is off the glide slope.
inline constexpr int kCells = 12;
inline constexpr double kCellDeg = 1.7 / kCells;
inline constexpr double kCellSpacingM = 0.3;
/// Of the middle of the lens, in the ship's axes.
glm::dvec3 lens_position_m();
/// The angle above the horizon at which cell `index`, from the lowest, is seen.
double cell_angle_rad(int index);

} // namespace carrier

/// Where the ship is at one moment.
struct CarrierPose {
    FieldFrame ship; ///< Its axes, see above.
    glm::dvec3 velocity_ecef_m_s{0.0};

    /// The frame of the landing area, as for a runway: origin at its middle on deck, -Z along it.
    FieldFrame landing_area() const;
    glm::dvec3 deck_to_ecef(const carrier::DeckPositionM& place, double above_deck_m = 0.0) const {
        return ship.position_to_ecef(carrier::ship_from_deck(place, above_deck_m));
    }
};

/// The course of the ship: a straight line at constant speed through open water, a function of time alone, so
/// that a repeated flight finds it in the same place.
class CarrierTrack {
public:
    /// The course the game uses: from off Sterling Naval Air Station to the south.
    static CarrierTrack off_sterling() { return {{470.0, 455.0}, glm::radians(170.0)}; }

    CarrierTrack(const MapPositionKm& start_km, double course_rad)
        : start_km_(start_km), course_rad_(course_rad) {}

    MapPositionKm position_km(double seconds) const;
    CarrierPose pose(double seconds) const;
    double course_rad() const { return course_rad_; }

private:
    glm::dvec3 on_water_ecef_m(double seconds) const;

    MapPositionKm start_km_;
    double course_rad_; ///< On the map, clockwise from north.
};

} // namespace circuit::world
