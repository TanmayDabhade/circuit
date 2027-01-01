#include "world/airport_layout.h"

#include "world/field_frame.h"
#include "world/plan_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <glm/geometric.hpp>
#include <numbers>

namespace circuit::world {
namespace {

// docs/reference/WORLD_GENERATION.md, "Airfields". Distances are from the runway's centreline.
constexpr double kTaxiwayM = 180.0;
constexpr double kTaxiwayWidthM = 23.0;
constexpr double kFarSideOfApronM = 330.0;
constexpr double kStandsM = 280.0;
constexpr double kStandSpacingM = 45.0;
constexpr double kEndLinkM = 30.0; ///< From the end of the runway.
/// The old simulator had no holding position. ICAO Annex 14, table 3-2: 90 m for a precision approach runway
/// of code number 4, which is the largest distance asked of any runway here.
constexpr double kHoldM = 90.0;

glm::dvec2 along(const Airfield& airfield) {
    return {std::sin(airfield.heading_rad), -std::cos(airfield.heading_rad)}; // The map's y points south.
}

/// Puts a rectangle on the side of the apron: `near_m` and `far_m` are distances from the centreline.
Pavement beside(Pavement::Kind kind, int side, double near_m, double far_m, double from_along_m,
                double to_along_m) {
    const double a = side * near_m;
    const double b = side * far_m;
    return {kind, {std::min(a, b), from_along_m}, {std::max(a, b), to_along_m}};
}

} // namespace

MapPositionKm map_from_field(const Airfield& airfield, const FieldPositionM& position) {
    const glm::dvec2 forward = along(airfield);
    const glm::dvec2 right(-forward.y, forward.x);
    return airfield.centre_km + (right * position.x + forward * position.y) / 1000.0;
}

FieldPositionM field_from_map(const Airfield& airfield, const MapPositionKm& position) {
    const glm::dvec2 forward = along(airfield);
    const glm::dvec2 offset_m = (position - airfield.centre_km) * 1000.0;
    return {glm::dot(offset_m, glm::dvec2(-forward.y, forward.x)), glm::dot(offset_m, forward)};
}

bool Pavement::contains(const FieldPositionM& position) const {
    return position.x >= from_m.x && position.x <= to_m.x && position.y >= from_m.y && position.y <= to_m.y;
}

simulation::SurfaceKind AirportLayout::surface_at(const FieldPositionM& position) const {
    for (const Pavement& pavement : pavements) {
        if (pavement.contains(position)) {
            return pavement.kind == Pavement::Kind::kRunway ? simulation::SurfaceKind::kRunway
                                                            : simulation::SurfaceKind::kTaxiway;
        }
    }
    return simulation::SurfaceKind::kTerrain;
}

AirportLayout airport_layout(const Airfield& airfield) {
    using Kind = TaxiNode::Kind;
    const int side = airfield.apron_side;
    const double half_length = airfield.length_m / 2.0;
    const double half_width = airfield.runway_width_m() / 2.0;
    const double half_taxiway = kTaxiwayWidthM / 2.0;
    const double end_link = half_length - kEndLinkM;
    const std::array links = {-end_link, -airfield.length_m / 6.0, airfield.length_m / 6.0, end_link};

    AirportLayout layout;
    layout.stand_heading_rad = -side * std::numbers::pi / 2.0;
    layout.pavements.push_back(
        {Pavement::Kind::kRunway, {-half_width, -half_length}, {half_width, half_length}});
    layout.pavements.push_back(beside(Pavement::Kind::kTaxiway, side, kTaxiwayM - half_taxiway,
                                      kTaxiwayM + half_taxiway, links.front() - half_taxiway,
                                      links.back() + half_taxiway));
    const double half_apron = airfield.stands * kStandSpacingM / 2.0 + 72.0; // Service bays at both ends.
    layout.pavements.push_back(beside(Pavement::Kind::kApron, side, kTaxiwayM + half_taxiway,
                                      kFarSideOfApronM, -half_apron, half_apron));

    const auto add = [&](Kind kind, double distance_m, double along_m) {
        layout.nodes.push_back({kind, {side * distance_m, along_m}});
        return static_cast<int>(layout.nodes.size()) - 1;
    };
    std::vector<int> junctions;
    int previous = -1;
    for (const double link : links) {
        layout.pavements.push_back(beside(Pavement::Kind::kTaxiway, side, half_width,
                                          kTaxiwayM - half_taxiway, link - half_taxiway,
                                          link + half_taxiway));
        const int runway = add(Kind::kRunway, 0.0, link);
        const int hold = add(Kind::kHold, kHoldM, link);
        junctions.push_back(add(Kind::kTaxiway, kTaxiwayM, link));
        layout.edges.push_back({runway, hold});
        layout.edges.push_back({hold, junctions.back()});
        if (previous >= 0) {
            layout.edges.push_back({previous, runway});
        }
        previous = runway;
    }
    for (int i = 0; i < airfield.stands; ++i) {
        const double place = (i - (airfield.stands - 1) / 2.0) * kStandSpacingM;
        layout.stands.push_back(add(Kind::kStand, kStandsM, place));
        junctions.push_back(add(Kind::kTaxiway, kTaxiwayM, place));
        layout.edges.push_back({layout.stands.back(), junctions.back()});
    }
    // The parallel taxiway, from junction to junction.
    std::ranges::sort(junctions, {},
                      [&](int node) { return layout.nodes[static_cast<std::size_t>(node)].position_m.y; });
    for (std::size_t i = 1; i < junctions.size(); ++i) {
        layout.edges.push_back({junctions[i - 1], junctions[i]});
    }
    if (const double offset = std::abs(parallel_runway_m(airfield)); offset > 0) {
        layout.pavements.push_back(beside(Pavement::Kind::kRunway, -side, offset - half_width,
                                          offset + half_width, -half_length, half_length));
        for (const double link : {-end_link, end_link}) {
            layout.pavements.push_back(beside(Pavement::Kind::kTaxiway, -side, half_width,
                                              offset - half_width, link - half_taxiway, link + half_taxiway));
        }
    }
    return layout;
}

std::vector<double> arresting_cables(const Airfield& airfield) {
    // 1,500 ft behind the threshold: docs/reference/SPEED_BRAKE_AND_HOOK.md.
    constexpr double kFromThresholdM = 1500 * 0.3048;
    constexpr double kShortestRunwayM = 2400.0;
    if (airfield.length_m < kShortestRunwayM || airfield.name.find("Air ") == std::string::npos) {
        return {};
    }
    const double place = airfield.length_m / 2.0 - kFromThresholdM;
    return {-place, place};
}

int runway_number(const Airfield& airfield, bool opposite) {
    const double degrees = airfield.heading_rad * 180.0 / std::numbers::pi + (opposite ? 180.0 : 0.0);
    const auto tens = static_cast<int>(std::lround(degrees / 10.0)) % 36;
    return tens > 0 ? tens : tens + 36;
}

std::string runway_designator(const Airfield& airfield, bool opposite, bool parallel) {
    auto number = std::format("{:02}", runway_number(airfield, opposite));
    if (const auto offset = parallel_runway_m(airfield); offset != 0) {
        const bool primary_left = (offset > 0) != opposite;
        number += primary_left != parallel ? 'L' : 'R';
    }
    return number;
}

core::MeshData taxiway_mesh(const AirportLayout& layout, double runway_shoulder_m) {
    core::MeshData mesh;

    for (const Pavement& pavement : layout.pavements) {
        if (pavement.kind == Pavement::Kind::kRunway) {
            continue;
        }
        double x0 = pavement.from_m.x;
        double x1 = pavement.to_m.x;
        for (const auto& strip : layout.pavements) {
            if (strip.kind != Pavement::Kind::kRunway)
                continue;
            if (x0 == strip.to_m.x)
                x0 += runway_shoulder_m;
            if (x1 == strip.from_m.x)
                x1 -= runway_shoulder_m;
        }
        add_rectangle(mesh, {x0, -pavement.to_m.y}, {x1, -pavement.from_m.y}, 0.0);
    }
    return mesh;
}

core::MeshData grounds_mesh(const AirportLayout& layout) {
    // Our own choice, about as wide as the cleared strip of a large runway. The ground is level that far.
    constexpr double kMarginM = 120.0;
    constexpr double kApproachM = 930.0;
    constexpr double kApproachHalfWidthM = 45.0;
    FieldPositionM from = layout.pavements.front().from_m;
    FieldPositionM to = layout.pavements.front().to_m;
    const double end = to.y;
    for (const Pavement& pavement : layout.pavements) {
        from = glm::min(from, pavement.from_m);
        to = glm::max(to, pavement.to_m);
    }
    core::MeshData mesh;
    add_rectangle(mesh, {from.x - kMarginM, -(to.y + kMarginM)}, {to.x + kMarginM, -(from.y - kMarginM)},
                  0.0);
    const double begin = to.y + kMarginM;
    add_rectangle(mesh, {-kApproachHalfWidthM, begin}, {kApproachHalfWidthM, end + kApproachM}, 0.0);
    add_rectangle(mesh, {-kApproachHalfWidthM, -(end + kApproachM)}, {kApproachHalfWidthM, -begin}, 0.0);
    return mesh;
}

PlacedMesh place_on_field(const core::MeshData& flat, const Airfield& airfield, double raised_m) {
    const auto place = [&](const glm::dvec3& position) {
        return simulation::ecef_from_geodetic(
            geodetic_from_map(map_from_field(airfield, {position.x, -position.z}),
                              airfield.elevation_m + raised_m + position.y));
    };
    PlacedMesh placed{place(glm::dvec3(0.0)), flat};
    const FieldFrame field(geodetic_from_map(airfield.centre_km, airfield.elevation_m), airfield.heading_rad);
    for (std::size_t i = 0; i < flat.positions.size(); ++i) {
        placed.mesh.positions[i] = place(glm::dvec3(flat.positions[i])) - placed.centre_ecef_m;
        // Over 2 km the vertical turns by 0.02 degrees, which normals may ignore.
        placed.mesh.normals[i] = field.vector_to_ecef(glm::dvec3(flat.normals[i]));
    }
    return placed;
}

} // namespace circuit::world
