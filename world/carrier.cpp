#include "world/carrier.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <glm/geometric.hpp>

namespace circuit::world {
namespace carrier {
namespace {

struct EdgePoint {
    double forward_m;
    double side_m;
};

// The plan of the flight deck, estimated from photographs from above and fitted to the published length and
// width.
constexpr std::array<EdgePoint, 9> kPort{{{0.0, -18.0},
                                          {28.0, -20.5},
                                          {62.0, -33.0},
                                          {104.0, -38.5},
                                          {140.0, -42.3},
                                          {226.0, -42.3},
                                          {246.0, -25.0},
                                          {290.0, -20.5},
                                          {kLengthM, -16.0}}};
constexpr std::array<EdgePoint, 8> kStarboard{{{0.0, 22.0},
                                               {24.0, 24.5},
                                               {44.0, 33.0},
                                               {64.0, kDeckWidthM - 42.3},
                                               {226.0, kDeckWidthM - 42.3},
                                               {252.0, 25.0},
                                               {292.0, 20.0},
                                               {kLengthM, 15.0}}};

constexpr double kLandingStartM = 6.0; ///< Of its centreline at the stern, to starboard. Estimated.

double side_at(std::span<const EdgePoint> edge, double forward_m) {
    std::size_t next = 1;
    while (next + 1 < edge.size() && edge[next].forward_m < forward_m) {
        ++next;
    }
    const EdgePoint& b = edge[next];
    const EdgePoint& a = edge[next - 1];
    return std::lerp(a.side_m, b.side_m, (forward_m - a.forward_m) / (b.forward_m - a.forward_m));
}

// Estimated from photographs.
constexpr std::array<IslandBlock, 5> kIsland{{{{21.0, 112.0}, {32.0, 146.0}, 0.0, 9.0},
                                              {{21.5, 116.0}, {31.0, 142.0}, 9.0, 15.0},
                                              {{21.0, 124.0}, {31.0, 142.0}, 15.0, 21.0},
                                              {{24.0, 127.0}, {29.0, 135.0}, 21.0, 27.0},
                                              {{25.7, 129.7}, {27.3, 131.3}, 27.0, 43.0}}};

} // namespace

std::optional<DeckEdges> deck_edges(double forward_m) {
    if (!(forward_m >= 0.0 && forward_m <= kLengthM)) {
        return std::nullopt;
    }
    return DeckEdges{side_at(kPort, forward_m), side_at(kStarboard, forward_m)};
}

bool on_deck(const DeckPositionM& place) {
    const auto edges = deck_edges(place.y);
    return edges && place.x >= edges->port_m && place.x <= edges->starboard_m;
}

DeckPositionM from_landing_area(double along_m, double right_m) {
    const double angle = glm::radians(kDeckAngleDeg);
    const DeckPositionM ahead(-std::sin(angle), std::cos(angle));
    const DeckPositionM right(ahead.y, -ahead.x);
    return DeckPositionM(kLandingStartM, 0.0) + ahead * along_m + right * right_m;
}

int nearest_wire(double along_m) {
    return static_cast<int>(
        std::clamp(std::round((along_m - kFirstWireM) / kWireSpacingM), 0.0, kWires - 1.0));
}

double landing_length_m() {
    // The left edge runs at 9 degrees into the port edge of the deck, which is straight there.
    const DeckPositionM left = from_landing_area(0.0, -kLandingWidthM / 2.0);
    return (left.x + 42.3) / std::sin(glm::radians(kDeckAngleDeg));
}

std::span<const CatapultTrack> catapults() {
    // The places are estimated. Over the bow the shuttles stop 4 m before the edge.
    static const auto tracks = [] {
        const auto track = [](const DeckPositionM& from, const DeckPositionM& towards) {
            return CatapultTrack{from, from + glm::normalize(towards - from) * kStrokeM};
        };
        const double start = kLengthM - 4.0 - kStrokeM;
        return std::array{track({10.5, start}, {9.5, kLengthM}), track({-7.0, start}, {-9.0, kLengthM}),
                          track(from_landing_area(132.0, 5.5), from_landing_area(230.0, 1.5)),
                          track(from_landing_area(128.0, -9.0), from_landing_area(230.0, -9.5))};
    }();
    return tracks;
}

std::span<const IslandBlock> island() {
    return kIsland;
}

glm::dvec3 ship_from_deck(const DeckPositionM& place, double above_deck_m) {
    return {place.x, kDeckHeightM + above_deck_m, kLengthM / 2.0 - place.y};
}

glm::dvec3 lens_position_m() {
    // Outside the port edge of the deck beside the landing area. Its height follows from the rest: a pilot
    // whose hook is about to touch between the wires sits kEyeAheadM farther and kEyeUpM above the deck, and
    // sees the ball in the middle. Both for the F/A-18C at its approach attitude; estimated from our model.
    constexpr double kAlongM = 135.0;
    constexpr double kOutM = 32.0;
    constexpr double kEyeAheadM = 10.5;
    constexpr double kEyeUpM = 4.6;
    const double beyond_eye = kAlongM - (kTouchdownM + kEyeAheadM);
    return ship_from_deck(from_landing_area(kAlongM, -kOutM),
                          kEyeUpM - beyond_eye * std::tan(glm::radians(kGlideSlopeDeg)));
}

double cell_angle_rad(int index) {
    return glm::radians(kGlideSlopeDeg + (index - (kCells - 1) / 2.0) * kCellDeg);
}

} // namespace carrier

FieldFrame CarrierPose::landing_area() const {
    const auto middle = deck_to_ecef(carrier::from_landing_area(carrier::landing_length_m() / 2.0));
    return {simulation::geodetic_from_ecef(middle),
            ship.heading_rad() - glm::radians(carrier::kDeckAngleDeg)};
}

MapPositionKm CarrierTrack::position_km(double seconds) const {
    return start_km_ + MapPositionKm(std::sin(course_rad_), -std::cos(course_rad_)) *
                           (carrier::kSpeedM_s / 1000.0 * seconds);
}

glm::dvec3 CarrierTrack::on_water_ecef_m(double seconds) const {
    return simulation::ecef_from_geodetic(geodetic_from_map(position_km(seconds), 0.0));
}

CarrierPose CarrierTrack::pose(double seconds) const {
    const glm::dvec3 here = on_water_ecef_m(seconds);
    // Over two seconds the course bends by less than a tenth of a millimetre.
    const glm::dvec3 velocity = (on_water_ecef_m(seconds + 1.0) - on_water_ecef_m(seconds - 1.0)) / 2.0;
    const simulation::GeodeticPosition place = simulation::geodetic_from_ecef(here);
    const glm::dvec3 way = simulation::LocalFrame(place).vector_to_local(velocity);
    return {FieldFrame(place, std::atan2(way.x, -way.z)), velocity};
}

} // namespace circuit::world
