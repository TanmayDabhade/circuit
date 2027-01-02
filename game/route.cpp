#include "game/route.h"

#include "game/chart.h"
#include "game/circuit_guide.h"
#include "simulation/environment_state.h"
#include "world/airport_layout.h"
#include "world/approach_guidance.h"
#include "world/carrier.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>

namespace circuit::game {
namespace {

constexpr double kFoot = 0.3048;
constexpr double kNauticalMileM = 1852.0;

/// The point of the departure, from docs/reference/GAMEPLAY.md, "Flight plan".
constexpr double kDepartureM = 5'000.0;
constexpr double kDepartureHeightM = 3'000.0 * kFoot;
/// Long enough to line up on at the speed of the circuit.
constexpr double kEntryM = 5'000.0;
/// Of the straight-in approach: level at this height from the first fix until the glide path is met.
constexpr double kFinalHeightM = 2'000.0 * kFoot;
constexpr double kLevelFinalM = 4'000.0;
/// Over mountains a flight by instruments stays 2,000 ft above everything within 4 NM of its course (14 CFR
/// 91.177). Courses here are flown by eye, so a narrower strip is enough.
constexpr double kClearanceM = 2'000.0 * kFoot;
constexpr double kStripKm = 2.0;
constexpr double kSampleKm = 0.5;
/// 1,000 ft in 3 NM, the usual rule of thumb; 3.1 degrees.
constexpr double kDescent = 1'000.0 * kFoot / (3.0 * kNauticalMileM);
/// Later and steeper where hills are before the point, but not so late that the speed brake is needed.
const double kSteepestDescent = std::tan(glm::radians(6.0));
/// Above the hills under the descent.
constexpr double kDescentClearanceM = 1'000.0 * kFoot;
/// Room for the turn onto the route.
constexpr double kFirstTurnKm = 6.0;

/// The approach to a carrier by instruments (CV NATOPS, Case III): level at 1,200 ft from 10 NM behind it.
constexpr double kShipHeightM = 1'200.0 * kFoot;
constexpr double kShipEntryM = 10.0 * kNauticalMileM;

/// Of a turn onto the next leg.
constexpr double kTurnBankRad = glm::radians(45.0);
constexpr double kNearestTurnM = 500.0;
constexpr double kFarthestTurnM = 6'000.0;

double rounded_up(double height_m, double step_ft) {
    return std::ceil(height_m / kFoot / step_ft - 1e-6) * step_ft * kFoot;
}

double distance_m(const world::MapPositionKm& from, const world::MapPositionKm& to) {
    return 1000.0 * glm::distance(from, to);
}

struct Way {
    double highest_m = 0.0;
    double descent = kDescent; ///< The gentlest that clears the hills, but never gentler than usual.
};

/// From a place to a point that is reached at `altitude_m`.
Way survey(const world::TerrainFunction& world, const world::MapPositionKm& from, const RoutePoint& point) {
    const double length_km = glm::distance(from, point.position_km);
    const glm::dvec2 along = length_km > 0.0 ? (point.position_km - from) / length_km : glm::dvec2(0.0, 1.0);
    const glm::dvec2 aside(-along.y, along.x);
    Way way;
    const int samples = static_cast<int>((length_km + kFirstTurnKm) / kSampleKm);
    for (int i = 0; i <= samples; ++i) {
        const double at_km = i * kSampleKm - kFirstTurnKm;
        const double strip_km = at_km < kFirstTurnKm ? kFirstTurnKm : kStripKm;
        const int beside = static_cast<int>(strip_km / kSampleKm);
        for (int j = -beside; j <= beside; ++j) {
            const double side_km = j * kSampleKm;
            const double ground_m = world.at(from + at_km * along + side_km * aside).height_m;
            way.highest_m = std::max(way.highest_m, ground_m);
            const double to_go_m = 1000.0 * (length_km - std::max(at_km, 0.0));
            if (to_go_m > 1000.0 * kSampleKm) {
                way.descent =
                    std::max(way.descent, (ground_m + kDescentClearanceM - point.altitude_m) / to_go_m);
            }
        }
    }
    return way;
}

double clear_of(const Way& way) {
    return rounded_up(way.highest_m + kClearanceM, 500.0);
}

/// The departure and the player's own points. Returns where the arrival is flown to from.
world::MapPositionKm begin_route(Route& route, const world::MapPositionKm& from_km,
                                 const world::Airfield* departure, std::span<const RoutePoint> own) {
    route.from_km = from_km;
    world::MapPositionKm at_km = from_km;
    if (departure != nullptr) {
        at_km = world::map_from_field(*departure, {0.0, departure->length_m / 2.0 + kDepartureM});
        route.points.push_back({"DEP", at_km, departure->elevation_m + kDepartureHeightM});
    }
    route.own_begin = route.points.size();
    for (const RoutePoint& point : own) {
        route.points.push_back(point);
        at_km = point.position_km;
    }
    route.arrival_begins = route.points.size();
    return at_km;
}

/// The altitudes before the arrival, when its points are known.
void finish_route(const world::TerrainFunction& world, Route& route) {
    const auto before = [&](std::size_t i) {
        return i == 0 ? route.from_km : route.points[i - 1].position_km;
    };
    const RoutePoint& first = route.points[route.arrival_begins];
    const Way last = survey(world, before(route.arrival_begins), first);
    route.safe_altitude_m = std::max(first.altitude_m, clear_of(last));
    route.descent = last.descent;
    // Over its own points the aircraft is high enough for the legs on both sides, and no higher before the
    // last leg than the descent there allows.
    double after_m = std::min(
        route.safe_altitude_m,
        first.altitude_m + route.descent * distance_m(before(route.arrival_begins), first.position_km));
    for (std::size_t i = route.arrival_begins; i-- > route.own_begin;) {
        RoutePoint& point = route.points[i];
        const double leg_m = clear_of(survey(world, before(i), point));
        point.altitude_m = std::max(leg_m, after_m);
        after_m = leg_m;
    }
}

} // namespace

CircuitSide circuit_side(const world::TerrainFunction& world, const world::Airfield& airfield) {
    // What the circuits of all aircraft need, with room for a wide turn.
    constexpr double kOutKm = 7.0;
    constexpr double kBeforeKm = 9.5;
    constexpr double kBeyondKm = 6.0;
    // 500 ft below a circuit of 1,500 ft.
    constexpr double kHillM = 1'000.0 * kFoot;
    const auto highest_m = [&](double side) {
        double highest = 0.0;
        for (int i = 0; i <= static_cast<int>(kOutKm / kSampleKm); ++i) {
            for (int j = static_cast<int>(-kBeforeKm / kSampleKm);
                 j <= static_cast<int>(kBeyondKm / kSampleKm); ++j) {
                const double x = i * kSampleKm;
                const double y = j * kSampleKm;
                const double ends_m = y < 0.0 ? -airfield.length_m / 2.0 : airfield.length_m / 2.0;
                const auto place = world::map_from_field(airfield, {side * 1000.0 * x, 1000.0 * y + ends_m});
                highest = std::max(highest, world.at(place).height_m - airfield.elevation_m);
            }
        }
        return highest;
    };
    return highest_m(-1.0) > kHillM && highest_m(1.0) < kHillM ? CircuitSide::kRight : CircuitSide::kLeft;
}

Arrival suggested_arrival(const world::Airfield& destination, const world::MapPositionKm& from_km) {
    constexpr double kFarM = 20'000.0;
    const world::FieldPositionM from = world::field_from_map(destination, from_km);
    const bool behind = -from.y > std::abs(from.x); // Within 45 degrees of the line of landing.
    return behind && glm::length(from) > kFarM ? Arrival::kStraightIn : Arrival::kPattern;
}

Route plan_route(const world::TerrainFunction& world, const world::Airfield& destination, Arrival arrival,
                 const CircuitGuide& circuit, const world::MapPositionKm& from_km,
                 const world::Airfield* departure, std::span<const RoutePoint> own) {
    Route route;
    route.destination = destination.ident;
    route.arrival = arrival;
    const double ground_m = destination.elevation_m;
    const auto add = [&](std::string_view name, const world::FieldPositionM& place, double height_m) {
        route.points.push_back({name, world::map_from_field(destination, place), ground_m + height_m});
    };
    const bool same_field = departure != nullptr && departure->ident == destination.ident && own.empty();
    const world::MapPositionKm way_from_km =
        begin_route(route, from_km, same_field ? nullptr : departure, own);
    const double half_m = destination.length_m / 2.0;
    const double glide = std::tan(glm::radians(world::ApproachGuidance::kGlidePathDeg));
    if (arrival == Arrival::kStraightIn && !same_field) {
        const double meets_m = kFinalHeightM / glide - world::ApproachGuidance::kAimPointM;
        add("IAF", {0.0, -half_m - meets_m - kLevelFinalM}, kFinalHeightM);
        route.circuit_begins = route.points.size();
        add("FAF", {0.0, -half_m - meets_m}, kFinalHeightM);
    } else {
        // For a circuit on the left, or its mirror image.
        const double outside = circuit.side() == CircuitSide::kRight ? 1.0 : -1.0;
        const double width_m = circuit.width_m();
        const glm::dvec2 downwind(outside * width_m, 0.0);
        if (!same_field) {
            // At an angle of 45 degrees from outside. From the other side across the runway's middle, unless
            // hills are there. Both as in FAA AC 90-66C.
            add("ENTRY", downwind + kEntryM * glm::normalize(glm::dvec2(outside, 1.0)), circuit.height_m());
            const bool from_outside = outside * world::field_from_map(destination, way_from_km).x >= 0.0;
            if (!from_outside) {
                const RoutePoint across{"ENTRY",
                                        world::map_from_field(destination, {-outside * kEntryM, 0.0}),
                                        ground_m + circuit.height_m()};
                if (survey(world, way_from_km, across).descent <= kSteepestDescent) {
                    route.points.back() = across;
                }
            }
        }
        add("DOWNWIND", downwind, circuit.height_m());
        route.circuit_begins = same_field ? 0 : route.points.size();
        const double base_y_m = -half_m - circuit.final_m() - circuit.turn_radius_m();
        add("BASE", {downwind.x, base_y_m}, circuit.height_m());
        add("FINAL", {0.0, base_y_m}, circuit.final_height_m());
    }
    add("RWY", {0.0, -half_m}, 0.0);
    finish_route(world, route);
    return route;
}

Route plan_ship_route(const world::TerrainFunction& world, const world::FieldFrame& landing,
                      const world::MapPositionKm& from_km, const world::Airfield* departure,
                      std::span<const RoutePoint> own) {
    Route route;
    route.destination = kShipIdent;
    route.arrival = Arrival::kStraightIn;
    begin_route(route, from_km, departure, own);
    const auto add = [&](std::string_view name, double behind_m, double altitude_m) {
        const auto place = simulation::geodetic_from_ecef(landing.position_to_ecef({0.0, 0.0, behind_m}));
        route.points.push_back({name, world::map_from_geodetic(place), altitude_m});
    };
    const double meets_m = (kShipHeightM - world::carrier::kDeckHeightM) /
                           std::tan(glm::radians(world::carrier::kGlideSlopeDeg));
    add("IAF", kShipEntryM, kShipHeightM);
    route.circuit_begins = route.points.size();
    add("FAF", meets_m, kShipHeightM);
    add("SHIP", 0.0, world::carrier::kDeckHeightM);
    finish_route(world, route);
    return route;
}

bool RouteFollower::update(const world::MapPositionKm& position_km, double speed_m_s) {
    const bool before_circuit = !in_circuit_;
    while (!in_circuit_) {
        const RoutePoint& point = route_.points[next_];
        const world::MapPositionKm& before =
            next_ == 0 ? route_.from_km : route_.points[next_ - 1].position_km;
        const glm::dvec2 in = point.position_km - before;
        const glm::dvec2 out = route_.points[next_ + 1].position_km - point.position_km;
        const glm::dvec2 to_go = point.position_km - position_km;
        // Where a turn must begin that ends on the next leg; never so early that the point is missed by far.
        const double turn_rad =
            std::min(std::abs(std::remainder(std::atan2(out.x, out.y) - std::atan2(to_go.x, to_go.y),
                                             2.0 * std::numbers::pi)),
                     glm::radians(120.0));
        const double radius_m =
            speed_m_s * speed_m_s / (simulation::kStandardGravityM_s2 * std::tan(kTurnBankRad));
        const double early_m = std::clamp(radius_m * std::tan(turn_rad / 2.0), kNearestTurnM, kFarthestTurnM);
        const double to_go_m = 1000.0 * glm::length(to_go);
        const bool passed = to_go_m < kFarthestTurnM && glm::dot(in, to_go) < 0.0;
        if (to_go_m > early_m && !passed) {
            return false;
        }
        ++next_;
        in_circuit_ = next_ >= route_.circuit_begins;
    }
    return before_circuit;
}

void RouteFollower::update(const CircuitGuide& circuit) {
    const std::size_t last = route_.points.size() - 1;
    switch (circuit.leg()) {
    case CircuitGuide::Leg::kDownwind:
        next_ = last - 2;
        break;
    case CircuitGuide::Leg::kBase:
        next_ = last - 1;
        break;
    case CircuitGuide::Leg::kFinal:
        next_ = route_.arrival == Arrival::kStraightIn && !circuit.on_glide_path() ? last - 1 : last;
        break;
    case CircuitGuide::Leg::kTakeoff:
    case CircuitGuide::Leg::kClimb:
    case CircuitGuide::Leg::kCrosswind:
        next_ = last - std::min<std::size_t>(last, 3); // DOWNWIND: once round, perhaps again.
        break;
    case CircuitGuide::Leg::kRollout:
    case CircuitGuide::Leg::kDone:
        next_ = last;
        break;
    }
}

bool RouteFollower::off_track(const world::MapPositionKm& position_km) const {
    constexpr double kNearKm = 15.0; // Where the turns of the arrival begin.
    if (next_ < route_.own_begin || in_circuit_) {
        return false;
    }
    const world::MapPositionKm& to = route_.points[next_].position_km;
    const world::MapPositionKm& from = next_ == 0 ? route_.from_km : route_.points[next_ - 1].position_km;
    const double length_km = glm::distance(from, to);
    if (length_km == 0.0 || glm::distance(position_km, to) < kNearKm) {
        return false;
    }
    const glm::dvec2 along = (to - from) / length_km;
    const glm::dvec2 off = position_km - from;
    return std::abs(off.x * along.y - off.y * along.x) > 0.75 * kStripKm ||
           glm::dot(off, along) < -0.75 * kStripKm;
}

double RouteFollower::altitude_m(const world::MapPositionKm& position_km) const {
    const RoutePoint& point = route_.points[next_];
    if (next_ != route_.arrival_begins) {
        return point.altitude_m;
    }
    return std::min(route_.safe_altitude_m,
                    point.altitude_m + route_.descent * distance_m(position_km, point.position_km));
}

std::string RouteFollower::prompt(const world::MapPositionKm& position_km, double altitude_m,
                                  double speed_m_s) const {
    constexpr double kSlowDownM = 10.0 * kNauticalMileM;
    constexpr double kLevelM = 150.0;
    const RoutePoint& point = route_.points[next_];
    const BearingRange way = bearing_range(position_km, point.position_km);
    const double wanted_m = this->altitude_m(position_km);
    const long wanted_ft = std::lround(wanted_m / kFoot / 100.0) * 100;
    const long heading = std::lround(way.bearing_deg) % 360;
    std::string text = std::format("{} via {}: heading {:03}, {:.1f} NM, ", route_.destination, point.name,
                                   heading == 0 ? 360 : heading, way.range_nm);
    const bool near = next_ >= route_.arrival_begins && way.range_nm * kNauticalMileM < kSlowDownM;
    text += altitude_m < wanted_m - kLevelM   ? std::format("climb to {} ft", wanted_ft)
            : altitude_m > wanted_m + kLevelM ? std::format("descend to {} ft", wanted_ft)
                                              : std::format("{} ft", wanted_ft);
    if (near) {
        text += std::format(", slow to {} kt", std::lround(speed_m_s * 3600.0 / kNauticalMileM / 5.0) * 5);
    }
    return text;
}

} // namespace circuit::game
