#include "game/tower.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/geometric.hpp>
#include <limits>
#include <numbers>
#include <utility>

namespace circuit::game {
namespace {

using Kind = world::TaxiNode::Kind;

/// Aircraft nearer to the centreline than the holding positions are in the way.
constexpr double kRunwayStripM = 80.0;
constexpr double kAtHoldM = 40.0;
constexpr double kAtStandM = 20.0;
/// From the final approach fix, docs/reference/GAMEPLAY.md, "Flight plan".
constexpr double kFinalM = 7000.0;
constexpr double kFinalHalfWidthM = 700.0;
constexpr double kFinalHeightM = 700.0;

} // namespace

Tower::Tower(const world::Airfield& airfield)
    : layout_(world::airport_layout(airfield)), half_runway_m_(airfield.length_m / 2.0),
      runway_(world::runway_designator(airfield)) {
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < layout_.nodes.size(); ++i) {
        if (layout_.nodes[i].kind == Kind::kHold && layout_.nodes[i].position_m.y < nearest) {
            nearest = layout_.nodes[i].position_m.y;
            hold_ = static_cast<int>(i);
        }
    }
}

void Tower::observe(const TowerTraffic& pilot) {
    if (!pilot.on_ground && pilot.height_m > 15.0) { // Higher than any bounce.
        departing_ = false;
        route_ = {};
    }
}

std::string Tower::where_from(const TowerTraffic& pilot) {
    constexpr double kNauticalMileM = 1852.0;
    const double bearing = std::atan2(-pilot.position_m.x, -pilot.position_m.y) - pilot.heading_rad;
    const auto hours = std::lround(bearing / (2.0 * std::numbers::pi) * 12.0);
    const long clock = ((hours % 12) + 12) % 12;
    const auto miles = std::lround(glm::length(pilot.position_m) / kNauticalMileM);
    return std::format("at your {} o'clock, {}", clock == 0 ? 12 : clock,
                       miles == 0   ? "less than a mile"
                       : miles == 1 ? "1 mile"
                                    : std::format("{} miles", miles));
}

bool Tower::on_runway(const TowerTraffic& aircraft) const {
    return aircraft.on_ground && std::abs(aircraft.position_m.x) < kRunwayStripM &&
           std::abs(aircraft.position_m.y) < half_runway_m_ + kRunwayStripM;
}

bool Tower::on_final(const TowerTraffic& aircraft) const {
    return !aircraft.on_ground && aircraft.height_m < kFinalHeightM &&
           std::abs(aircraft.position_m.x) < kFinalHalfWidthM &&
           aircraft.position_m.y > -half_runway_m_ - kFinalM && aircraft.position_m.y < half_runway_m_;
}

TowerReply Tower::taxi_to(int node, const TowerTraffic& pilot, Clearance clearance, std::string text) {
    route_ = world::find_taxi_route(layout_, pilot.position_m, pilot.heading_rad, node);
    return {clearance, std::move(text)};
}

TowerReply Tower::call(const TowerTraffic& pilot, std::span<const TowerTraffic> others) {
    observe(pilot);
    const bool runway_taken =
        std::ranges::any_of(others, [this](const auto& other) { return on_runway(other); });
    const bool final_taken =
        std::ranges::any_of(others, [this](const auto& other) { return on_final(other); });
    const auto distance_to = [&](int node) {
        return glm::distance(layout_.nodes[static_cast<std::size_t>(node)].position_m, pilot.position_m);
    };

    if (!pilot.on_ground) {
        return runway_taken ? TowerReply{Clearance::kExpectGoAround,
                                         std::format("Runway {} is occupied, continue, be ready to go around",
                                                     runway_)}
                            : TowerReply{Clearance::kLand, std::format("Runway {}, {}, cleared to land",
                                                                       runway_, where_from(pilot))};
    }
    const bool at_stand =
        std::ranges::any_of(layout_.stands, [&](int stand) { return distance_to(stand) < kAtStandM; });
    if (at_stand) {
        departing_ = true;
    }
    if (departing_) {
        if (on_runway(pilot) || distance_to(hold_) < kAtHoldM) {
            if (runway_taken) {
                return {Clearance::kHoldPosition, "Hold position, the runway is occupied"};
            }
            if (final_taken) {
                return {Clearance::kHoldPosition, "Hold position, traffic on final"};
            }
            route_ = {};
            return {Clearance::kTakeoff, std::format("Runway {}, cleared for takeoff", runway_)};
        }
        return taxi_to(hold_, pilot, Clearance::kTaxiToRunway,
                       std::format("Taxi to the holding position of runway {}", runway_));
    }
    // The stand with the shortest way that nobody else is on.
    int best = -1;
    double shortest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < layout_.stands.size(); ++i) {
        const glm::dvec2 place = layout_.nodes[static_cast<std::size_t>(layout_.stands[i])].position_m;
        if (std::ranges::any_of(others, [&](const auto& other) {
                return other.on_ground && glm::distance(other.position_m, place) < kAtStandM;
            })) {
            continue;
        }
        const auto way =
            world::find_taxi_route(layout_, pilot.position_m, pilot.heading_rad, layout_.stands[i]);
        if (!way.points.empty() && way.length_m() < shortest) {
            shortest = way.length_m();
            best = static_cast<int>(i);
        }
    }
    if (best < 0) {
        return {Clearance::kHoldPosition, "Hold position, all stands are taken"};
    }
    return taxi_to(layout_.stands[static_cast<std::size_t>(best)], pilot, Clearance::kTaxiToStand,
                   std::format("Welcome back, taxi to stand {}", best + 1));
}

std::string Tower::taxi_prompt(const TowerTraffic& pilot) const {
    if (route_.points.empty()) {
        return "Call the tower with <T>";
    }
    const world::TaxiStep step = world::next_taxi_step(route_, pilot.position_m);
    if (step.then == world::TaxiStep::Then::kArrive && step.distance_m < kAtStandM) {
        return departing_ ? "Stop here and call the tower with <T>" : "Stop here. <Backspace> starts again";
    }
    const auto metres = std::lround(step.distance_m / 10.0) * 10;
    switch (step.then) {
    case world::TaxiStep::Then::kLeft:
        return std::format("Taxi {} m, then turn left", metres);
    case world::TaxiStep::Then::kRight:
        return std::format("Taxi {} m, then turn right", metres);
    case world::TaxiStep::Then::kArrive:
        break;
    }
    return std::format("Taxi {} m {}", metres, departing_ ? "to the holding position" : "to the stand");
}

} // namespace circuit::game
