#pragma once

#include "world/field_frame.h"
#include "world/terrain_function.h"

#include <array>
#include <cstddef>
#include <glm/vec2.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace circuit::game {

class CircuitGuide;
enum class CircuitSide;

/// How to come to a runway.
enum class Arrival {
    kPattern,    ///< Onto the downwind leg at the runway's middle, then base and final.
    kStraightIn, ///< Onto the glide path from far out.
};

struct RoutePoint {
    std::string_view name; ///< Of a constant.
    world::MapPositionKm position_km{0.0};
    double altitude_m = 0.0; ///< Above mean sea level, over the point.

    bool operator==(const RoutePoint&) const = default;
};

/// The names of the points a player adds, in their order. There are no more than these.
inline constexpr std::array<std::string_view, 6> kOwnPointNames{"WP1", "WP2", "WP3", "WP4", "WP5", "WP6"};
/// Where a route to the aircraft carrier ends, as on the map.
inline constexpr std::string_view kShipIdent = "CVN";

/// The way from a place to a runway, landing in the direction the tower uses.
struct Route {
    std::string destination; ///< Identifier of the airfield, or kShipIdent.
    Arrival arrival = Arrival::kPattern;
    world::MapPositionKm from_km{0.0};
    double safe_altitude_m = 0.0; ///< Clears the ground on the last leg before the arrival.
    double descent = 0.0;         ///< From there to that point: height lost over distance flown.
    std::vector<RoutePoint> points;
    /// The first that the player added; before it comes the one of the departure, if there is one.
    std::size_t own_begin = 0;
    /// The first of the arrival.
    std::size_t arrival_begins = 0;
    /// Those from here on are flown in the circuit, where CircuitGuide leads.
    std::size_t circuit_begins = 0;

    bool operator==(const Route&) const = default;
};

/// Left, as is usual, unless hills there are as high as the circuit and the right is clear.
CircuitSide circuit_side(const world::TerrainFunction& world, const world::Airfield& airfield);

/// Straight in for who comes from behind the threshold and far enough out, else the pattern.
Arrival suggested_arrival(const world::Airfield& destination, const world::MapPositionKm& from_km);

/// `circuit` is the one of the destination: its sizes follow from the aircraft. With `departure` the way
/// begins with a takeoff from that runway; if it is the destination's, the route is the circuit. `own` are
/// places to come by first, in this order; their altitudes are chosen here.
Route plan_route(const world::TerrainFunction& world, const world::Airfield& destination, Arrival arrival,
                 const CircuitGuide& circuit, const world::MapPositionKm& from_km,
                 const world::Airfield* departure = nullptr, std::span<const RoutePoint> own = {});

/// To the aircraft carrier: from behind, level, then down the glide slope of its landing light. `landing` is
/// the frame of its landing area.
Route plan_ship_route(const world::TerrainFunction& world, const world::FieldFrame& landing,
                      const world::MapPositionKm& from_km, const world::Airfield* departure = nullptr,
                      std::span<const RoutePoint> own = {});

/// Follows a route: which point is next, and what to do on the way there.
class RouteFollower {
public:
    explicit RouteFollower(Route route) : route_(std::move(route)), in_circuit_(route_.circuit_begins == 0) {}

    /// Any number of times per second, in the air, until the circuit begins. True if it just did.
    bool update(const world::MapPositionKm& position_km, double speed_m_s);
    /// In the circuit the guide says which leg it is.
    void update(const CircuitGuide& circuit);
    /// Near the ship, which has no circuit: `next` is the point to head for.
    void head_for(std::size_t next) { next_ = next; }
    /// The same way with new sizes, for an aircraft that became lighter or a ship that sailed on.
    void resize(Route route) { route_ = std::move(route); }

    const Route& route() const { return route_; }
    std::size_t next() const { return next_; }
    bool in_circuit() const { return in_circuit_; }

    /// So far beside the way to the next point that the ground below was not looked at. Then
    /// the route must be planned again from there.
    bool off_track(const world::MapPositionKm& position_km) const;

    /// The altitude to be at now: level, then down to the next point.
    double altitude_m(const world::MapPositionKm& position_km) const;
    /// What to do, in one line, before the circuit begins. `speed_m_s` is the one to have at the circuit.
    std::string prompt(const world::MapPositionKm& position_km, double altitude_m, double speed_m_s) const;

private:
    Route route_;
    std::size_t next_ = 0;
    bool in_circuit_;
};

} // namespace circuit::game
