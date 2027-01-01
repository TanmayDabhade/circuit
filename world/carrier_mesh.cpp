#include "world/carrier_mesh.h"

#include "world/airport_lights.h"
#include "world/carrier.h"
#include "world/paint_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace circuit::world {
namespace {

using namespace carrier;
using Color = AirportLight::Color;
using Beam = AirportLight::Beam;

// Linear colours. The navy's haze grey and dark deck grey, by eye from photographs.
constexpr Paint kHull{0.26, 0.29, 0.31};
constexpr Paint kBoot{0.015, 0.015, 0.017};
constexpr Paint kSteel{0.04, 0.04, 0.04};
constexpr Paint kWhite{0.62, 0.62, 0.60};
constexpr Paint kYellow{0.60, 0.38, 0.03};
constexpr Paint kRed{0.45, 0.03, 0.02};
constexpr Paint kGlass{0.02, 0.03, 0.035, 0.25};

constexpr double kGalleryM = 3.0;    ///< The deck and the galleries below its edge.
constexpr double kPaintM = 0.02;     ///< Markings above the deck, as on runways.
constexpr double kSlabM = 4.0;       ///< The deck in patches of this size, so that it can look worn.
constexpr double kFirstHullM = 6.0;  ///< Where the water meets the stern.
constexpr double kBelowWaterM = 2.0; ///< So that no gap opens above coarse tiles of the sea.

/// Aircraft lifts at the edge of the deck: three to starboard, one to port. Places and size estimated.
struct Lift {
    double from_m;
    double side;
};
constexpr std::array<Lift, 4> kLifts{{{66.0, 1.0}, {160.0, 1.0}, {198.0, 1.0}, {72.0, -1.0}}};
constexpr double kLiftM = 21.0;

/// A number from 0 to 1 that looks random and is the same everywhere.
double scatter(int a, int b) {
    auto h = static_cast<std::uint32_t>(a) * 374761393U + static_cast<std::uint32_t>(b) * 668265263U;
    h = (h ^ (h >> 13U)) * 1274126177U;
    return static_cast<double>((h ^ (h >> 16U)) & 0xFFFFU) / 65535.0;
}

/// A flat surface whose front is turned towards `out`.
void add_facing(core::MeshData& mesh, std::array<glm::dvec3, 4> corners, const glm::dvec3& out,
                const Paint& paint) {
    const glm::dvec3 twice_area = glm::cross(corners[2] - corners[0], corners[3] - corners[1]);
    if (glm::length(twice_area) < 1e-3) {
        return; // Where the deck is no wider than the hull, nothing lies between the two.
    }
    if (glm::dot(twice_area, out) < 0.0) {
        std::swap(corners[1], corners[3]);
    }
    // Corners may coincide, but not those at the first one, which sets the direction of the surface.
    while (glm::distance(corners[0], corners[1]) < 1e-3 || glm::distance(corners[0], corners[3]) < 1e-3) {
        std::ranges::rotate(corners, corners.begin() + 1);
    }
    add_face(mesh, corners, paint);
}

Paint deck_paint(const DeckPositionM& place, int column, int row) {
    // Tires and wires wear the landing area dark around the touchdown point and the nose wheels' track.
    const DeckPositionM from = place - from_landing_area(0.0);
    const DeckPositionM ahead = from_landing_area(1.0) - from_landing_area(0.0);
    const double along = glm::dot(from, ahead);
    const double right = glm::dot(from, DeckPositionM(ahead.y, -ahead.x));
    const double worn = std::exp(-right * right / 50.0) * std::exp(-std::pow((along - 90.0) / 70.0, 2.0));
    const double shade = (0.064 + 0.006 * scatter(column, row)) * (1.0 - 0.5 * worn);
    return {shade, shade * 1.02, shade * 1.05};
}

/// The edges at a place that is known to lie on the deck.
DeckEdges edges_at(double along_m) {
    const std::optional<DeckEdges> edges = deck_edges(along_m);
    if (!edges) {
        throw std::logic_error("no deck " + std::to_string(along_m) + " m from the stern");
    }
    return *edges;
}

void add_deck(core::MeshData& mesh) {
    const int rows = static_cast<int>(std::ceil(kLengthM / kSlabM));
    for (int row = 0; row < rows; ++row) {
        const double y0 = kLengthM * row / rows;
        const double y1 = kLengthM * (row + 1) / rows;
        const DeckEdges e0 = edges_at(y0);
        const DeckEdges e1 = edges_at(std::min(y1, kLengthM));
        const int columns = static_cast<int>(std::ceil((e0.starboard_m - e0.port_m) / kSlabM));
        for (int column = 0; column < columns; ++column) {
            const double left = static_cast<double>(column) / columns;
            const double right = static_cast<double>(column + 1) / columns;
            const auto at = [&](const DeckEdges& edges, double share, double y) {
                return DeckPositionM(std::lerp(edges.port_m, edges.starboard_m, share), y);
            };
            add_face(mesh,
                     {ship_from_deck(at(e0, left, y0)), ship_from_deck(at(e0, right, y0)),
                      ship_from_deck(at(e1, right, y1)), ship_from_deck(at(e1, left, y1))},
                     deck_paint(at(e0, (left + right) / 2.0, (y0 + y1) / 2.0), column, row));
        }
        // The edge, down to the galleries and under them to the hull.
        for (const double side : {-1.0, 1.0}) {
            const double x0 = side < 0.0 ? e0.port_m : e0.starboard_m;
            const double x1 = side < 0.0 ? e1.port_m : e1.starboard_m;
            add_facing(mesh,
                       {ship_from_deck({x0, y0}), ship_from_deck({x1, y1}),
                        ship_from_deck({x1, y1}, -kGalleryM), ship_from_deck({x0, y0}, -kGalleryM)},
                       {side, 0.0, 0.0}, kHull);
        }
    }
    for (const double end : {0.0, kLengthM}) {
        const DeckEdges edges = edges_at(end);
        add_facing(mesh,
                   {ship_from_deck({edges.port_m, end}), ship_from_deck({edges.starboard_m, end}),
                    ship_from_deck({edges.starboard_m, end}, -kGalleryM),
                    ship_from_deck({edges.port_m, end}, -kGalleryM)},
                   {0.0, 0.0, end > 0.0 ? -1.0 : 1.0}, kHull);
    }
}

/// Half the beam of the hull at the water, and below the galleries. Estimated, but for the largest.
double half_beam_m(double forward_m, double height_share) {
    const double water = kWaterlineBeamM / 2.0;
    const double to_bow = (kLengthM - 9.0 * (1.0 - height_share) - forward_m) / 120.0;
    const double bow =
        std::sqrt(std::clamp(1.0 - std::pow(1.0 - std::clamp(to_bow, 0.0, 1.0), 2.0), 0.0, 1.0));
    const double stern = 0.86 + 0.14 * std::clamp(forward_m / 50.0, 0.0, 1.0);
    const double flare = 1.0 + 0.10 * height_share;
    return std::max(water * bow * stern * flare, 0.15);
}

void add_hull(core::MeshData& mesh) {
    constexpr int kStations = 44;
    constexpr double kBootM = 1.2;
    const double top_m = kDeckHeightM - kGalleryM;
    // The sponsons that carry the deck beside the hull slope outwards from here. Estimated.
    constexpr double kSponsonM = 9.5;
    const std::array<double, 4> heights{-kBelowWaterM, kBootM, 5.0, kSponsonM};
    const double last = kLengthM - 1.0;
    const auto forward = [&](int i) {
        return std::lerp(kFirstHullM, last, static_cast<double>(i) / kStations);
    };
    const auto at = [&](double y, std::size_t level, double side) {
        const double height = heights[level];
        const DeckEdges edges = edges_at(y);
        const double half = std::min(half_beam_m(y, std::clamp(height / top_m, 0.0, 1.0)),
                                     side < 0.0 ? -edges.port_m : edges.starboard_m);
        return glm::dvec3(side * half, height, kLengthM / 2.0 - y);
    };
    for (const double side : {-1.0, 1.0}) {
        for (int i = 0; i < kStations; ++i) {
            const double y0 = forward(i);
            const double y1 = forward(i + 1);
            for (std::size_t level = 0; level + 1 < heights.size(); ++level) {
                add_facing(mesh,
                           {at(y0, level, side), at(y1, level, side), at(y1, level + 1, side),
                            at(y0, level + 1, side)},
                           {side, 0.0, 0.0}, level == 0 ? kBoot : kHull);
            }
            const auto edge = [&](double y) {
                const DeckEdges edges = edges_at(y);
                return ship_from_deck({side < 0.0 ? edges.port_m : edges.starboard_m, y}, -kGalleryM);
            };
            const Paint shade{0.16, 0.18, 0.19};
            add_facing(mesh, {at(y0, 3, side), at(y1, 3, side), edge(y1), edge(y0)}, {side, -1.0, 0.0},
                       shade);
        }
    }
    // The doors of the hangar behind the lifts.
    for (const Lift& lift : kLifts) {
        const auto slope = [&](double y, double share) {
            const DeckEdges edges = edges_at(y);
            const glm::dvec3 top =
                ship_from_deck({lift.side < 0.0 ? edges.port_m : edges.starboard_m, y}, -kGalleryM);
            return glm::mix(at(y, 3, lift.side), top, share) + glm::dvec3(0.15 * lift.side, -0.15, 0.0);
        };
        const double y0 = lift.from_m + 1.5;
        const double y1 = lift.from_m + kLiftM - 1.5;
        add_facing(mesh, {slope(y0, 0.1), slope(y1, 0.1), slope(y1, 0.95), slope(y0, 0.95)},
                   {lift.side, -1.0, 0.0}, {0.02, 0.022, 0.025, 0.02});
    }
    for (std::size_t level = 0; level + 1 < heights.size(); ++level) {
        add_facing(mesh,
                   {at(kFirstHullM, level, -1.0), at(kFirstHullM, level, 1.0),
                    at(kFirstHullM, level + 1, 1.0), at(kFirstHullM, level + 1, -1.0)},
                   {0.0, 0.0, 1.0}, level == 0 ? kBoot : kHull);
    }
    // Below the round-down at the stern.
    const DeckEdges stern = edges_at(0.0);
    add_facing(mesh,
               {at(kFirstHullM, 3, -1.0), at(kFirstHullM, 3, 1.0),
                ship_from_deck({stern.starboard_m, 0.0}, -kGalleryM),
                ship_from_deck({stern.port_m, 0.0}, -kGalleryM)},
               {0.0, -1.0, 0.0}, kHull);
}

void line(core::MeshData& mesh, const DeckPositionM& from, const DeckPositionM& to, double width_m,
          const Paint& paint) {
    add_line(mesh, ship_from_deck(from, kPaintM), ship_from_deck(to, kPaintM), {0.0, 1.0, 0.0}, width_m,
             paint);
}

void add_markings(core::MeshData& mesh) {
    const double length = landing_length_m();
    const double half = kLandingWidthM / 2.0;
    for (const double side : {-1.0, 1.0}) {
        // The line on the right goes on to the edge of the deck, past where the left one leaves it.
        line(mesh, from_landing_area(2.5, side * half), from_landing_area(length - 1.0, side * half), 0.45,
             kWhite);
    }
    const int dashes = static_cast<int>((length - 8.0) / 9.0) + 1;
    for (int i = 0; i < dashes; ++i) {
        const double along = 2.0 + 9.0 * i;
        line(mesh, from_landing_area(along), from_landing_area(along + 5.0), 0.9, kYellow);
    }
    // The foul line: nothing may stand beyond it while aircraft land.
    const int short_dashes = static_cast<int>((length - 6.0) / 6.0) + 1;
    for (int i = 0; i < short_dashes; ++i) {
        const double along = 3.0 + 6.0 * i;
        line(mesh, from_landing_area(along, half + 1.6), from_landing_area(along + 2.6, half + 1.6), 0.3,
             kRed);
    }
    // Catapults: two over the bow, two over the angled deck. Places estimated, 310 ft long.
    constexpr double kCatapultM = 310 * 0.3048;
    const std::array<std::array<DeckPositionM, 2>, 4> catapults{
        {{{{10.5, kLengthM - 4.0 - kCatapultM}, {9.5, kLengthM - 4.0}}},
         {{{-7.0, kLengthM - 4.0 - kCatapultM}, {-9.0, kLengthM - 4.0}}},
         {{from_landing_area(140.0, 5.5), from_landing_area(140.0 + kCatapultM, 1.5)}},
         {{from_landing_area(136.0, -9.0), from_landing_area(136.0 + kCatapultM - 6.0, -9.5)}}}};
    for (const auto& [from, to] : catapults) {
        line(mesh, from, to, 0.9, {0.11, 0.11, 0.11});
        line(mesh, from, to, 0.12, kSteel);
        // The blast deflector lies flat behind it.
        const DeckPositionM back = glm::normalize(from - to);
        const DeckPositionM across(back.y, -back.x);
        const DeckPositionM middle = from + back * 17.0;
        line(mesh, middle - across * 5.0, middle + across * 5.0, 4.2, {0.10, 0.10, 0.10});
    }
    for (const Lift& lift : kLifts) {
        constexpr double kDepthM = 15.0;
        const DeckEdges edges = edges_at(lift.from_m);
        const double edge = lift.side > 0.0 ? edges.starboard_m : edges.port_m;
        const double inner = edge - lift.side * kDepthM;
        line(mesh, {inner, lift.from_m}, {inner, lift.from_m + kLiftM}, 0.25, kYellow);
        line(mesh, {inner, lift.from_m}, {edge, lift.from_m}, 0.25, kYellow);
        line(mesh, {inner, lift.from_m + kLiftM}, {edge, lift.from_m + kLiftM}, 0.25, kYellow);
    }
    add_text(mesh, ship_from_deck({-7.2, kLengthM - 20.0}, kPaintM), {1.0, 0.0, 0.0}, {0.0, 0.0, -1.0}, "68",
             12.0, kWhite);
}

void add_wires(core::MeshData& mesh) {
    constexpr double kWireM = 0.035; // 1 3/8 inches.
    const double half = kLandingWidthM / 2.0 + 2.0;
    for (int wire = 0; wire < kWires; ++wire) {
        const double along = kFirstWireM + wire * kWireSpacingM;
        const glm::dvec3 from = ship_from_deck(from_landing_area(along, -half), 0.08);
        const glm::dvec3 to = ship_from_deck(from_landing_area(along, half), 0.08);
        const glm::dvec3 back = glm::normalize(glm::cross(to - from, {0.0, 1.0, 0.0}));
        add_box(mesh, from, to - from, {0.0, kWireM, 0.0}, back * kWireM, kSteel);
        for (const double side : {-1.0, 1.0}) {
            const DeckPositionM sheave = from_landing_area(along, side * half);
            add_box(mesh, ship_from_deck(sheave - DeckPositionM(0.5, 0.5)), {1.0, 0.0, 0.0}, {0.0, 0.2, 0.0},
                    {0.0, 0.0, -1.0}, kYellow);
        }
    }
}

void box(core::MeshData& mesh, const DeckPositionM& from, const DeckPositionM& to, double bottom_m,
         double top_m, const Paint& paint) {
    add_box(mesh, ship_from_deck(from, bottom_m), {to.x - from.x, 0.0, 0.0}, {0.0, top_m - bottom_m, 0.0},
            {0.0, 0.0, from.y - to.y}, paint);
}

void add_island(core::MeshData& mesh) {
    for (const IslandBlock& block : island()) {
        box(mesh, block.from, block.to, block.bottom_m, block.top_m, kHull);
    }
    // The windows of the bridge, the yards of the mast, and the antennas.
    for (const double floor : {17.2, 11.2}) {
        const IslandBlock& block = island()[floor > 15.0 ? 2 : 1];
        box(mesh, block.from - DeckPositionM(0.06), block.to + DeckPositionM(0.06), floor, floor + 1.2,
            kGlass);
    }
    box(mesh, {20.5, 129.8}, {32.5, 131.2}, 33.0, 33.5, kHull);
    box(mesh, {22.5, 130.0}, {30.5, 131.0}, 38.0, 38.4, kHull);
    box(mesh, {25.0, 136.0}, {28.0, 141.0}, 21.0, 27.5, kHull);
    box(mesh, {22.0, 124.5}, {23.0, 131.0}, 22.0, 28.0, {0.20, 0.22, 0.23});
    // The number, on both sides.
    add_text(mesh, ship_from_deck({20.95, 134.0}, 3.0), {0.0, 0.0, 1.0}, {0.0, 1.0, 0.0}, "68", 4.5, kWhite);
    add_text(mesh, ship_from_deck({32.05, 124.5}, 3.0), {0.0, 0.0, -1.0}, {0.0, 1.0, 0.0}, "68", 4.5, kWhite);
}

/// The stand of the landing light, which hangs outside the port edge.
void add_lens(core::MeshData& mesh) {
    const glm::dvec3 lens = lens_position_m();
    const double half = kCells * kCellSpacingM / 2.0 + 0.2;
    // Behind the lights as seen from the approach.
    add_box(mesh, lens + glm::dvec3(-0.5, -half, -0.3), {1.0, 0.0, 0.0}, {0.0, 2.0 * half, 0.0},
            {0.0, 0.0, -0.8}, kSteel);
    add_box(mesh, lens + glm::dvec3(-5.0, -0.15, -0.3), {10.0, 0.0, 0.0}, {0.0, 0.3, 0.0}, {0.0, 0.0, -0.4},
            kSteel);
    add_box(mesh, lens + glm::dvec3(-5.0, -half - 0.3, 0.4), {10.0, 0.0, 0.0}, {0.0, 0.3, 0.0},
            {0.0, 0.0, -2.5}, kHull);
    add_box(mesh, lens + glm::dvec3(4.0, -half - 0.9, 0.0), {5.0, 0.0, 0.0}, {0.0, 0.5, 0.0},
            {0.0, 0.0, -1.5}, kHull);
}

} // namespace

core::MeshData carrier_mesh() {
    core::MeshData mesh;
    add_deck(mesh);
    add_hull(mesh);
    add_markings(mesh);
    add_wires(mesh);
    add_island(mesh);
    add_lens(mesh);
    return mesh;
}

core::MeshData carrier_wake() {
    constexpr double kFoamHeightM = 0.15;
    constexpr double kWakeM = 1200.0; // Estimated; real ones can be seen for miles.
    core::MeshData mesh;
    /// A strip in rows from the front to the back; each row has its places and how white the water is there.
    struct Point {
        double x;
        double z;
        double foam;
    };
    const auto strip = [&](const std::vector<std::vector<Point>>& rows) {
        const auto columns = static_cast<std::uint32_t>(rows.front().size());
        const auto first = static_cast<std::uint32_t>(mesh.positions.size());
        for (const auto& row : rows) {
            for (const Point& point : row) {
                mesh.positions.emplace_back(point.x, kFoamHeightM, point.z);
                mesh.normals.emplace_back(0.0F, 1.0F, 0.0F);
                mesh.colors.emplace_back(255, 255, 255,
                                         static_cast<std::uint8_t>(std::lround(255.0 * point.foam)));
            }
        }
        for (std::uint32_t row = 0; row + 1 < rows.size(); ++row) {
            for (std::uint32_t column = 0; column + 1 < columns; ++column) {
                const std::uint32_t a = first + row * columns + column;
                // Columns run to starboard and rows aft.
                for (const std::uint32_t index :
                     {a, a + columns, a + 1, a + 1, a + columns, a + columns + 1}) {
                    mesh.indices.push_back(index);
                }
            }
        }
    };
    const double stern_z = kLengthM / 2.0 - kFirstHullM;
    std::vector<std::vector<Point>> rows;
    for (int i = 0; i <= 40; ++i) {
        const double share = i / 40.0;
        const double behind = kWakeM * share * share;
        const double half = 17.0 + 0.045 * behind;
        const double foam = 0.85 * std::exp(-behind / 260.0) * (1.0 - share);
        rows.push_back({{-half, stern_z + behind, 0.0},
                        {-0.7 * half, stern_z + behind, 0.8 * foam},
                        {0.0, stern_z + behind, foam},
                        {0.7 * half, stern_z + behind, 0.8 * foam},
                        {half, stern_z + behind, 0.0}});
    }
    strip(rows);
    // What the bow throws aside, along the hull and on past the stern.
    for (const double side : {-1.0, 1.0}) {
        rows.clear();
        for (int i = 0; i <= 40; ++i) {
            const double from_bow = 10.0 + i * 13.0;
            const double y = kLengthM - from_bow;
            const double hull = y > kFirstHullM ? half_beam_m(y, 0.0) : half_beam_m(kFirstHullM, 0.0);
            const double wide = 1.5 + 0.055 * from_bow;
            const double foam = 0.95 * std::exp(-from_bow / 260.0) * (1.0 - i / 40.0);
            const double z = kLengthM / 2.0 - y;
            std::vector<Point> row{{side * (hull - 1.0), z, foam},
                                   {side * (hull + 0.5 * wide), z, 0.8 * foam},
                                   {side * (hull + wide), z, 0.0}};
            if (side < 0.0) {
                std::ranges::reverse(row);
            }
            rows.push_back(std::move(row));
        }
        strip(rows);
    }
    return mesh;
}

core::MeshData carrier_lights() {
    constexpr double kDeckCd = 30.0;    // Estimated.
    constexpr double kDatumCd = 4000.0; // Estimated: readable by day from 1.5 NM.
    constexpr double kBallCd = 15000.0; // As one light of a PAPI.
    core::MeshData mesh;
    const auto add = [&](const AirportLight& light) { add_light(mesh, light, light.position_m, light.axis); };
    const double length = landing_length_m();
    const double half = kLandingWidthM / 2.0;
    const glm::dvec3 up(0.0, 1.0, 0.0);
    const int rows = static_cast<int>((length - 3.0) / 12.0) + 1;
    for (int row = 0; row < rows; ++row) {
        const double along = 3.0 + 12.0 * row;
        for (const double right : {-half, 0.0, half}) {
            add({Color::kWhite, Beam::kAllRound, ship_from_deck(from_landing_area(along, right), 0.1), up,
                 kDeckCd});
        }
    }
    // Lights hang down the stern in the line of the landing area: they show from which side one comes.
    for (int i = 1; i <= 5; ++i) {
        add({Color::kRed, Beam::kAllRound,
             ship_from_deck(from_landing_area(0.0), -2.2 * i) + glm::dvec3(0.0, 0.0, 0.3), up, kDeckCd});
    }
    add({Color::kRed, Beam::kAllRound, ship_from_deck({26.5, 130.5}, 43.5), up, 100.0});

    const glm::dvec3 lens = lens_position_m();
    for (int side : {-1, 1}) {
        for (int i = 0; i < 5; ++i) {
            add({Color::kGreen,
                 Beam::kOneWay,
                 lens + glm::dvec3(side * (1.4 + 0.8 * i), 0.0, 0.0),
                 {0.0, 0.0, 1.0},
                 kDatumCd});
        }
    }
    // The cells look back along the landing area.
    const double turn = glm::radians(kDeckAngleDeg);
    const glm::dvec3 ahead(-std::sin(turn), 0.0, -std::cos(turn));
    for (int cell = 0; cell < kCells; ++cell) {
        const double angle = cell_angle_rad(cell);
        add({cell < 2 ? Color::kRed : Color::kYellow, Beam::kCell,
             lens + up * ((cell - (kCells - 1) / 2.0) * kCellSpacingM),
             up * std::cos(angle) + ahead * std::sin(angle), kBallCd});
    }
    return mesh;
}

} // namespace circuit::world
