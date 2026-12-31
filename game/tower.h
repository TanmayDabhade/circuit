#pragma once

#include "world/taxi_route.h"

#include <span>
#include <string>

namespace circuit::game {

/// An aircraft as the tower sees it, in the runway's axes.
struct TowerTraffic {
    world::FieldPositionM position_m{0.0};
    double heading_rad = 0.0; ///< From the runway's.
    double height_m = 0.0;    ///< Of the wheels above the field.
    bool on_ground = true;
};

enum class Clearance {
    kTaxiToRunway,
    kHoldPosition,
    kTakeoff,
    kLand,
    kExpectGoAround,
    kTaxiToStand,
};

struct TowerReply {
    Clearance clearance = Clearance::kHoldPosition;
    std::string text;
};

/// Speaks for the pilot and answers by situation, so one key is enough. Takeoffs and landings are along the
/// runway's heading.
class Tower {
public:
    explicit Tower(const world::Airfield& airfield);

    /// Once per step or frame: notices that the pilot has flown.
    void observe(const TowerTraffic& pilot);

    /// The pilot calls. A taxi clearance sets the route.
    TowerReply call(const TowerTraffic& pilot, std::span<const TowerTraffic> others);

    /// The way of the last taxi clearance; empty before one and after takeoff.
    const world::TaxiRoute& route() const { return route_; }
    /// The next turn on that way, or how to get one.
    std::string taxi_prompt(const TowerTraffic& pilot) const;

private:
    /// "at your 10 o'clock, 3 miles": the runway's middle, in nautical miles.
    static std::string where_from(const TowerTraffic& pilot);
    bool on_runway(const TowerTraffic& aircraft) const;
    bool on_final(const TowerTraffic& aircraft) const;
    TowerReply taxi_to(int node, const TowerTraffic& pilot, Clearance clearance, std::string text);

    world::AirportLayout layout_;
    double half_runway_m_;
    std::string runway_;
    int hold_ = 0; ///< The holding position at the start of the runway.
    bool departing_ = true;
    world::TaxiRoute route_;
};

} // namespace circuit::game
