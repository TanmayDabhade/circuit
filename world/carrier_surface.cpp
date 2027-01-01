#include "world/carrier_surface.h"

#include "world/escorts.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace circuit::world {
namespace {

/// Where a vertical line meets the sea, in the axes of the ship.
glm::dvec3 place_by_ship(const CarrierPose& carrier, simulation::GeodeticPosition position) {
    position.height_m = 0.0;
    return carrier.ship.position_to_local(simulation::ecef_from_geodetic(position));
}

/// Nothing if it is far from the ship.
std::optional<glm::dvec3> beside_ship(const CarrierPose& carrier,
                                      const simulation::GeodeticPosition& position) {
    const glm::dvec3 place = place_by_ship(carrier, position);
    return glm::length(place) < carrier::kLengthM ? std::optional(place) : std::nullopt;
}

carrier::DeckPositionM deck_from_ship(const glm::dvec3& place) {
    return {place.x, carrier::kLengthM / 2.0 - place.z};
}

} // namespace

simulation::SurfaceSample CarrierSurface::sample(const simulation::GeodeticPosition& position) const {
    const glm::dvec3 from_carrier = place_by_ship(carrier_, position);
    const auto place =
        glm::length(from_carrier) < carrier::kLengthM ? std::optional(from_carrier) : std::nullopt;
    if (!place || !carrier::on_deck(deck_from_ship(*place))) {
        simulation::SurfaceSample sample = ground_.sample(position);
        // The others are solid too, but no place to land on.
        for (const Escort& escort : escorts()) {
            const auto height_m = escort_height_m(escort.kind, from_carrier.x - escort.station_m.x,
                                                  from_carrier.z + escort.station_m.y);
            if (height_m) {
                sample.height_m = *height_m;
                sample.normal_ecef = carrier_.ship.vector_to_ecef({0.0, 1.0, 0.0});
                sample.kind = simulation::SurfaceKind::kTerrain;
                sample.velocity_ecef_m_s = carrier_.velocity_ecef_m_s;
            }
        }
        return sample;
    }
    const carrier::DeckPositionM deck = deck_from_ship(*place);
    double above_deck_m = 0.0;
    for (const carrier::IslandBlock& block : carrier::island()) {
        if (deck.x >= block.from.x && deck.x <= block.to.x && deck.y >= block.from.y &&
            deck.y <= block.to.y) {
            above_deck_m = std::max(above_deck_m, block.top_m);
        }
    }
    simulation::SurfaceSample sample;
    // The deck is flat and the sea is not: at the bow the water is 2 mm below the plane of the ship's axes.
    sample.height_m = carrier::kDeckHeightM + above_deck_m - place->y;
    sample.normal_ecef = carrier_.ship.vector_to_ecef({0.0, 1.0, 0.0});
    sample.kind = simulation::SurfaceKind::kDeck;
    sample.velocity_ecef_m_s = carrier_.velocity_ecef_m_s;
    return sample;
}

std::optional<simulation::ArrestingCable>
CarrierSurface::arresting_cable(const simulation::GeodeticPosition& position) const {
    const auto place = beside_ship(carrier_, position);
    if (!place || !carrier::on_deck(deck_from_ship(*place))) {
        return ground_.arresting_cable(position);
    }
    const glm::dvec2 from_start = deck_from_ship(*place) - carrier::from_landing_area(0.0);
    const double along_m =
        glm::dot(from_start, carrier::from_landing_area(1.0) - carrier::from_landing_area(0.0));
    const double wire_m = carrier::kFirstWireM + carrier::nearest_wire(along_m) * carrier::kWireSpacingM;
    const double half_m = carrier::kLandingWidthM / 2.0;
    return simulation::ArrestingCable{
        .from_ecef_m = carrier_.deck_to_ecef(carrier::from_landing_area(wire_m, -half_m)),
        .to_ecef_m = carrier_.deck_to_ecef(carrier::from_landing_area(wire_m, half_m)),
        .velocity_ecef_m_s = carrier_.velocity_ecef_m_s,
        .runout_m = carrier::kRunoutM};
}

std::optional<simulation::Catapult>
CarrierSurface::catapult(const simulation::GeodeticPosition& position) const {
    const auto place = beside_ship(carrier_, position);
    if (!place) {
        return std::nullopt;
    }
    const carrier::DeckPositionM deck = deck_from_ship(*place);
    const auto away_m = [&](const carrier::CatapultTrack& track) {
        const glm::dvec2 way = track.to - track.from;
        const double part = std::clamp(glm::dot(deck - track.from, way) / glm::dot(way, way), 0.0, 1.0);
        return glm::distance(deck, track.from + part * way);
    };
    const auto nearest = std::ranges::min_element(carrier::catapults(), {}, away_m);
    return simulation::Catapult{.from_ecef_m = carrier_.deck_to_ecef(nearest->from),
                                .to_ecef_m = carrier_.deck_to_ecef(nearest->to),
                                .velocity_ecef_m_s = carrier_.velocity_ecef_m_s,
                                .energy_j = carrier::kCatapultEnergyJ};
}

} // namespace circuit::world
