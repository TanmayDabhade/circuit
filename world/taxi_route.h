#pragma once

#include "world/airport_layout.h"

#include <vector>

namespace circuit::world {

/// The painted line from an aircraft to where it is going.
struct TaxiRoute {
    std::vector<FieldPositionM> points; ///< From the aircraft's place on the line. Empty: no route.

    double length_m() const;
};

/// The shortest way along the taxi lines. It crosses or uses the runway only if the aircraft is on it, or
/// going there. `heading_rad` is the aircraft's, from the runway's: on the runway a way that begins by
/// turning round is taken only if there is no other.
TaxiRoute find_taxi_route(const AirportLayout& layout, const FieldPositionM& from, double heading_rad,
                          int goal_node);

/// What a pilot following the route does next.
struct TaxiStep {
    enum class Then { kLeft, kRight, kArrive };
    double distance_m = 0.0;
    Then then = Then::kArrive;
};

/// `route` needs at least one point.
TaxiStep next_taxi_step(const TaxiRoute& route, const FieldPositionM& position);

} // namespace circuit::world
