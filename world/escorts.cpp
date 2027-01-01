#include "world/escorts.h"

#include "world/airport_lights.h"
#include "world/paint_mesh.h"
#include "world/ship_parts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <vector>

namespace circuit::world {
namespace {

constexpr Paint kDeck{0.075, 0.08, 0.085};
constexpr Paint kFunnel{0.03, 0.03, 0.032};
constexpr Paint kGlass{0.02, 0.03, 0.035, 0.25};
constexpr Paint kWhite{0.62, 0.62, 0.60};
constexpr double kBelowWaterM = 2.0; ///< So that no gap opens above coarse tiles of the sea.
constexpr double kPaintM = 0.03;

/// A piece of the superstructure: eight-sided, narrower at the top. Forward is measured from the stern,
/// heights from the water.
struct Block {
    double aft_m, fore_m;
    double half_width_m;
    double bottom_m, top_m;
    double lean_m;    ///< How far every side leans in on the way up.
    double chamfer_m; ///< How much of each corner is cut off.
    Paint paint = kHazeGrey;
};

/// A spar between two points, square in section.
struct Spar {
    glm::dvec3 from; ///< To starboard, up from the water, forward of the stern.
    glm::dvec3 to;
    double width_m;
};

/// An eight-sided radar antenna, flat on one side of a block.
struct RadarFace {
    std::size_t block;
    std::size_t side; ///< From this corner of outline() to the next.
};

struct HeightAt {
    double forward_m;
    double height_m;
};

struct Shape {
    double length_m;
    double beam_m;
    double water_share; ///< Beam at the water by that of the deck.
    double rake_m;      ///< How far the bow reaches beyond its foot.
    std::span<const HeightAt> deck;
    std::span<const Block> blocks;
    std::span<const Spar> spars;
    std::span<const RadarFace> radars;
    double windows_m; ///< Where the windows of the bridge begin, in the block that is the bridge.
    std::size_t bridge;
    glm::dvec2 landing_from_to_m; ///< The deck for helicopters, forward of the stern.
    glm::dvec3 masthead;
};

// Lengths and beams are published, everything else is estimated from photographs.
constexpr std::array<HeightAt, 6> kDestroyerDeck{
    {{0.0, 5.6}, {33.0, 5.9}, {60.0, 6.6}, {100.0, 7.6}, {130.0, 9.4}, {155.3, 12.0}}};
constexpr std::array<Block, 11> kDestroyerBlocks{{
    {33.0, 53.0, 8.6, 5.5, 13.2, 0.8, 0.5},           // The hangar.
    {41.0, 50.0, 5.0, 13.2, 16.5, 0.5, 1.2},          // On its roof.
    {52.0, 63.5, 5.2, 6.0, 18.5, 1.1, 1.5},           // The funnels.
    {53.5, 62.0, 3.6, 18.5, 20.3, 0.2, 1.0, kFunnel}, //
    {62.0, 92.0, 7.8, 6.2, 10.4, 0.5, 0.5},           // Between them.
    {74.0, 86.5, 5.4, 10.0, 20.5, 1.1, 1.5},          //
    {75.5, 85.0, 3.8, 20.5, 22.5, 0.2, 1.0, kFunnel}, //
    {88.0, 113.5, 9.3, 7.0, 15.8, 1.3, 5.0},          // The forward superstructure with its slanted faces.
    {92.0, 112.0, 7.9, 15.8, 19.2, 0.4, 4.4},         //
    {99.0, 111.5, 8.6, 19.2, 22.6, 0.2, 3.6},         // The bridge.
    {93.0, 103.0, 3.6, 22.6, 26.0, 0.5, 1.0},         //
}};
// The mast leans aft.
constexpr std::array<Spar, 9> kDestroyerSpars{{{{0.0, 22.0, 99.0}, {0.0, 46.0, 89.0}, 1.1},
                                               {{-3.0, 18.0, 90.0}, {0.0, 36.0, 93.0}, 0.7},
                                               {{3.0, 18.0, 90.0}, {0.0, 36.0, 93.0}, 0.7},
                                               {{-6.5, 31.0, 95.2}, {6.5, 31.0, 95.2}, 0.5},
                                               {{-5.0, 35.5, 93.3}, {5.0, 35.5, 93.3}, 0.45},
                                               {{-3.0, 40.0, 91.5}, {3.0, 40.0, 91.5}, 0.35},
                                               {{0.0, 46.0, 89.0}, {0.0, 49.0, 89.0}, 0.2},
                                               {{-4.0, 22.5, 104.0}, {-4.0, 28.0, 104.0}, 0.2},
                                               {{4.0, 22.5, 104.0}, {4.0, 28.0, 104.0}, 0.2}}};
// On the four slanted corners.
constexpr std::array<RadarFace, 4> kDestroyerRadars{{{7, 0}, {7, 2}, {7, 4}, {7, 6}}};
constexpr Shape kDestroyerShape{.length_m = 509.5 * 0.3048,
                                .beam_m = 66.5 * 0.3048,
                                .water_share = 0.89,
                                .rake_m = 11.0,
                                .deck = kDestroyerDeck,
                                .blocks = kDestroyerBlocks,
                                .spars = kDestroyerSpars,
                                .radars = kDestroyerRadars,
                                .windows_m = 20.6,
                                .bridge = 9,
                                .landing_from_to_m = {4.0, 32.0},
                                .masthead = {0.0, 46.5, 89.0}};

constexpr std::array<HeightAt, 6> kCruiserDeck{
    {{0.0, 5.4}, {24.0, 5.6}, {24.5, 7.9}, {110.0, 8.2}, {140.0, 9.6}, {172.8, 13.2}}};
constexpr std::array<Block, 12> kCruiserBlocks{{
    {45.0, 82.0, 7.6, 7.7, 13.6, 0.2, 0.2},            // The after house with the hangar.
    {50.0, 74.0, 6.9, 13.6, 18.2, 0.2, 0.2},           //
    {56.0, 68.0, 5.6, 18.2, 21.5, 0.2, 0.4},           //
    {72.0, 83.0, 4.6, 11.0, 22.6, 0.3, 0.8},           // The funnels.
    {73.0, 82.0, 3.5, 22.6, 24.8, 0.1, 0.6, kFunnel},  //
    {82.0, 100.0, 7.6, 7.7, 11.6, 0.1, 0.2},           //
    {94.0, 106.0, 4.6, 11.6, 23.6, 0.3, 0.8},          //
    {95.0, 105.0, 3.5, 23.6, 25.8, 0.1, 0.6, kFunnel}, //
    {103.0, 133.0, 7.5, 7.9, 15.0, 0.2, 0.3},          // The forward house, tall and square.
    {106.0, 132.0, 7.3, 15.0, 21.4, 0.1, 0.3},         //
    {116.0, 131.5, 7.1, 21.4, 25.0, 0.1, 1.0},         // The bridge.
    {111.0, 121.0, 3.4, 25.0, 28.0, 0.2, 0.6},         //
}};
// Two masts, each on four legs.
constexpr std::array<Spar, 14> kCruiserSpars{{{{-2.4, 21.0, 107.0}, {-0.6, 42.0, 109.0}, 0.45},
                                              {{2.4, 21.0, 107.0}, {0.6, 42.0, 109.0}, 0.45},
                                              {{-2.4, 21.0, 112.0}, {-0.6, 42.0, 110.0}, 0.45},
                                              {{2.4, 21.0, 112.0}, {0.6, 42.0, 110.0}, 0.45},
                                              {{-5.5, 34.0, 109.5}, {5.5, 34.0, 109.5}, 0.45},
                                              {{-4.0, 39.0, 109.5}, {4.0, 39.0, 109.5}, 0.35},
                                              {{0.0, 42.0, 109.5}, {0.0, 47.0, 109.5}, 0.3},
                                              {{-2.2, 18.0, 68.5}, {-0.6, 36.0, 70.0}, 0.4},
                                              {{2.2, 18.0, 68.5}, {0.6, 36.0, 70.0}, 0.4},
                                              {{-2.2, 18.0, 73.0}, {-0.6, 36.0, 71.0}, 0.4},
                                              {{2.2, 18.0, 73.0}, {0.6, 36.0, 71.0}, 0.4},
                                              {{-4.5, 30.0, 70.5}, {4.5, 30.0, 70.5}, 0.4},
                                              {{-1.6, 36.0, 70.5}, {1.6, 36.0, 70.5}, 0.9},
                                              {{0.0, 36.0, 70.5}, {0.0, 41.0, 70.5}, 0.25}}};
// Ahead and to starboard on the forward house, aft and to port on the other.
constexpr std::array<RadarFace, 4> kCruiserRadars{{{9, 3}, {9, 1}, {1, 7}, {1, 5}}};
constexpr Shape kCruiserShape{.length_m = 567.0 * 0.3048,
                              .beam_m = 55.0 * 0.3048,
                              .water_share = 0.96,
                              .rake_m = 12.0,
                              .deck = kCruiserDeck,
                              .blocks = kCruiserBlocks,
                              .spars = kCruiserSpars,
                              .radars = kCruiserRadars,
                              .windows_m = 23.0,
                              .bridge = 10,
                              .landing_from_to_m = {26.0, 44.0},
                              .masthead = {0.0, 47.5, 109.5}};

// One behind as the plane guard, clear of the approach, which comes from starboard of the ship's own wake.
// The others much nearer than in reality, where one would hardly see them.
constexpr double kNauticalMileM = 1852.0;
constexpr std::array<Escort, 4> kEscorts{
    {{EscortClass::kDestroyer, "81", {-280.0, -0.75 * kNauticalMileM}},
     {EscortClass::kCruiser, "59", {1.1 * kNauticalMileM, 0.7 * kNauticalMileM}},
     {EscortClass::kDestroyer, "96", {-0.95 * kNauticalMileM, 0.5 * kNauticalMileM}},
     {EscortClass::kDestroyer, "103", {1.5 * kNauticalMileM, -0.8 * kNauticalMileM}}}};

const Shape& shape_of(EscortClass kind) {
    return kind == EscortClass::kDestroyer ? kDestroyerShape : kCruiserShape;
}

double deck_height_m(const Shape& ship, double forward_m) {
    const auto next = std::ranges::find_if(ship.deck.subspan(1, ship.deck.size() - 2),
                                           [&](const HeightAt& at) { return at.forward_m >= forward_m; });
    const std::size_t i = 1 + static_cast<std::size_t>(next - (ship.deck.begin() + 1));
    const HeightAt& b = ship.deck[i];
    const HeightAt& a = ship.deck[i - 1];
    const double share = std::clamp((forward_m - a.forward_m) / (b.forward_m - a.forward_m), 0.0, 1.0);
    return std::lerp(a.height_m, b.height_m, share);
}

/// How far forward the hull reaches: at the water (0) and at the deck (1).
double bow_m(const Shape& ship, double level) {
    return ship.length_m - ship.rake_m * (1.0 - level);
}

double half_beam_m(const Shape& ship, double forward_m, double level) {
    const double share = forward_m / bow_m(ship, level);
    // Finer at the water than at the deck, which gives the bow its flare.
    const double widest = 0.62;
    const double fine = std::lerp(1.55, 2.6, level);
    const double bow = share > widest ? 1.0 - std::pow((share - widest) / (1.0 - widest), fine) : 1.0;
    const double stern = share < 0.35 ? 1.0 - 0.16 * std::pow(1.0 - share / 0.35, 2.0) : 1.0;
    const double half = ship.beam_m / 2.0 * std::lerp(ship.water_share, 1.0, level);
    return std::max(half * std::min(bow, 1.0) * stern, 0.08);
}

/// From places as the tables give them: to starboard, up, forward of the stern.
glm::dvec3 at(const Shape& ship, double right_m, double up_m, double forward_m) {
    return {right_m, up_m, ship.length_m / 2.0 - forward_m};
}

void add_hull(core::MeshData& mesh, const Shape& ship) {
    constexpr int kStations = 40;
    constexpr double kBootM = 0.9;
    const auto place = [&](double along, int level, double side) {
        // Below the water, the band at the water, half way up, and the edge of the deck.
        constexpr std::array<double, 4> kShares{0.0, 0.08, 0.5, 1.0};
        const double share = kShares.at(static_cast<std::size_t>(level));
        const double forward = along * bow_m(ship, share);
        const double deck = deck_height_m(ship, along * ship.length_m);
        const double height = level == 0 ? -kBelowWaterM : std::lerp(kBootM, deck, (share - 0.08) / 0.92);
        return at(ship, side * half_beam_m(ship, forward, share), height, forward);
    };
    const auto along = [&](int i) { return static_cast<double>(i) / kStations; };
    for (int i = 0; i < kStations; ++i) {
        for (const double side : {-1.0, 1.0}) {
            for (int level = 0; level < 3; ++level) {
                add_facing(mesh,
                           {place(along(i), level, side), place(along(i + 1), level, side),
                            place(along(i + 1), level + 1, side), place(along(i), level + 1, side)},
                           {side, 0.0, 0.0}, level == 0 ? kBootTop : kHazeGrey);
            }
        }
        add_facing(mesh,
                   {place(along(i), 3, -1.0), place(along(i), 3, 1.0), place(along(i + 1), 3, 1.0),
                    place(along(i + 1), 3, -1.0)},
                   {0.0, 1.0, 0.0}, kDeck);
    }
    for (int level = 0; level < 3; ++level) {
        add_facing(mesh,
                   {place(0.0, level, -1.0), place(0.0, level, 1.0), place(0.0, level + 1, 1.0),
                    place(0.0, level + 1, -1.0)},
                   {0.0, 0.0, 1.0}, level == 0 ? kBootTop : kHazeGrey);
    }
}

/// The eight corners at the height where the sides lean in by `lean_m`, seen from above.
std::array<glm::dvec2, 8> outline(const Block& block, double lean_m) {
    const double x = block.half_width_m - lean_m;
    const double aft = block.aft_m + lean_m;
    const double fore = block.fore_m - lean_m;
    const double c = block.chamfer_m;
    return {{{x - c, aft},
             {x, aft + c},
             {x, fore - c},
             {x - c, fore},
             {c - x, fore},
             {-x, fore - c},
             {-x, aft + c},
             {c - x, aft}}};
}

void add_block(core::MeshData& mesh, const Shape& ship, const Block& block) {
    const auto low = outline(block, 0.0);
    const auto high = outline(block, block.lean_m);
    for (std::size_t i = 0; i < low.size(); ++i) {
        const std::size_t j = (i + 1) % low.size();
        const glm::dvec2 middle = (low.at(i) + low.at(j)) / 2.0;
        const glm::dvec3 out(middle.x, 0.0, (block.aft_m + block.fore_m) / 2.0 - middle.y);
        // Away from the middle; the long sides and the ends are far enough from it for that.
        add_facing(mesh,
                   {at(ship, low.at(i).x, block.bottom_m, low.at(i).y),
                    at(ship, low.at(j).x, block.bottom_m, low.at(j).y),
                    at(ship, high.at(j).x, block.top_m, high.at(j).y),
                    at(ship, high.at(i).x, block.top_m, high.at(i).y)},
                   out, block.paint);
    }
    const auto top = [&](std::size_t i) { return at(ship, high.at(i).x, block.top_m, high.at(i).y); };
    const Paint roof = block.paint.r < 0.1 ? block.paint : Paint{0.17, 0.19, 0.20};
    for (const auto& corners :
         {std::array{top(0), top(1), top(6), top(7)}, std::array{top(1), top(2), top(5), top(6)},
          std::array{top(2), top(3), top(4), top(5)}}) {
        add_facing(mesh, corners, {0.0, 1.0, 0.0}, roof);
    }
}

void add_radar(core::MeshData& mesh, const Shape& ship, const RadarFace& radar) {
    constexpr double kRadiusM = 1.95;
    constexpr double kProudM = 0.06;
    const Block& block = ship.blocks[radar.block];
    const auto middle_at = [&](double share) {
        const auto corners = outline(block, block.lean_m * share);
        const glm::dvec2 middle = (corners.at(radar.side) + corners.at((radar.side + 1) % 8)) / 2.0;
        return at(ship, middle.x, std::lerp(block.bottom_m, block.top_m, share), middle.y);
    };
    const auto corners = outline(block, 0.0);
    const glm::dvec2 from = corners.at(radar.side);
    const glm::dvec2 to = corners.at((radar.side + 1) % 8);
    // Counter-clockwise from above, so the side runs to the right for whoever looks at it.
    const glm::dvec3 right = glm::normalize(at(ship, to.x, 0.0, to.y) - at(ship, from.x, 0.0, from.y));
    const glm::dvec3 up = glm::normalize(middle_at(1.0) - middle_at(0.0));
    const glm::dvec3 out = glm::normalize(glm::cross(right, up));
    const glm::dvec3 middle = middle_at(0.55) + out * kProudM;
    const auto corner = [&](int i) {
        const double angle = glm::radians(22.5 + 45.0 * i);
        return middle + (right * std::cos(angle) + up * std::sin(angle)) * kRadiusM;
    };
    for (const auto& quad : {std::array{0, 1, 2, 3}, std::array{0, 3, 4, 7}, std::array{4, 5, 6, 7}}) {
        add_facing(mesh, {corner(quad[0]), corner(quad[1]), corner(quad[2]), corner(quad[3])}, out,
                   {0.15, 0.165, 0.175});
    }
}

void add_spar(core::MeshData& mesh, const Shape& ship, const Spar& spar) {
    const glm::dvec3 from = at(ship, spar.from.x, spar.from.y, spar.from.z);
    const glm::dvec3 along = at(ship, spar.to.x, spar.to.y, spar.to.z) - from;
    const glm::dvec3 way = glm::normalize(along);
    const glm::dvec3 other = std::abs(way.y) > 0.7 ? glm::dvec3(0.0, 0.0, 1.0) : glm::dvec3(0.0, 1.0, 0.0);
    const glm::dvec3 right = glm::normalize(glm::cross(way, other)) * spar.width_m;
    const glm::dvec3 back = glm::normalize(glm::cross(right, way)) * spar.width_m;
    add_box(mesh, from - (right + back) / 2.0, right, along, back, kHazeGrey);
}

void add_windows(core::MeshData& mesh, const Shape& ship) {
    Block band = ship.blocks[ship.bridge];
    const double lean = band.lean_m * (ship.windows_m - band.bottom_m) / (band.top_m - band.bottom_m);
    band.half_width_m += 0.05 - lean;
    band.aft_m += lean - 0.05;
    band.fore_m += 0.05 - lean;
    band.bottom_m = ship.windows_m;
    band.top_m = ship.windows_m + 1.1;
    band.lean_m = 0.03;
    band.paint = kGlass;
    add_block(mesh, ship, band);
}

/// A circle to land a helicopter in, and lines to find its middle.
void add_landing_marks(core::MeshData& mesh, const Shape& ship) {
    const double from = ship.landing_from_to_m.x;
    const double to = ship.landing_from_to_m.y;
    const double middle = (from + to) / 2.0;
    const auto spot = [&](double right, double forward) {
        return at(ship, right, deck_height_m(ship, forward) + kPaintM, forward);
    };
    const auto line = [&](const glm::dvec2& a, const glm::dvec2& b) {
        add_line(mesh, spot(a.x, a.y), spot(b.x, b.y), {0.0, 1.0, 0.0}, 0.35, kWhite);
    };
    constexpr int kParts = 20;
    constexpr double kRadiusM = 4.5;
    const auto around = [&](int i) {
        const double angle = i * 6.283185307179586 / kParts;
        return glm::dvec2(kRadiusM * std::cos(angle), middle + kRadiusM * std::sin(angle));
    };
    for (int i = 0; i < kParts; ++i) {
        line(around(i), around(i + 1));
    }
    line({0.0, from}, {0.0, to});
    line({-6.0, to - 1.0}, {6.0, to - 1.0});
    line({-6.0, from}, {6.0, from});
}

/// The number on both sides of the bow.
void add_number(core::MeshData& mesh, const Shape& ship, std::string_view number) {
    constexpr double kCapitalM = 3.4;
    const double width = 0.8 * kCapitalM * static_cast<double>(number.size());
    const double aft = 0.83 * ship.length_m;
    const auto side_of = [&](double forward, double height) {
        const double deck = deck_height_m(ship, forward);
        return half_beam_m(ship, forward, std::clamp(height / deck, 0.0, 1.0));
    };
    const double low = 0.42 * deck_height_m(ship, aft);
    for (const double side : {-1.0, 1.0}) {
        // Along the hull, which curves and leans outwards: flat between its ends, and clear of the bulge.
        const auto on_hull = [&](double forward, double height) {
            return at(ship, side * (side_of(forward, height) + 0.45), height, forward);
        };
        const glm::dvec3 back = on_hull(aft, low);
        const glm::dvec3 front = on_hull(aft + width, low);
        const glm::dvec3 right = glm::normalize(side > 0.0 ? front - back : back - front);
        const glm::dvec3 slope =
            on_hull(aft + width / 2.0, low + kCapitalM) - on_hull(aft + width / 2.0, low);
        const glm::dvec3 up = glm::normalize(slope - right * glm::dot(slope, right));
        add_text(mesh, side > 0.0 ? back : front, right, up, number, kCapitalM, kWhite);
    }
}

} // namespace

std::span<const Escort> escorts() {
    return kEscorts;
}

double escort_length_m(EscortClass kind) {
    return shape_of(kind).length_m;
}

double escort_beam_m(EscortClass kind) {
    return shape_of(kind).beam_m;
}

FieldFrame escort_frame(const CarrierPose& carrier, const Escort& escort) {
    // Down to the water where it is: that is 1 m below the carrier's own plane at 3.5 km.
    auto place = simulation::geodetic_from_ecef(
        carrier.ship.position_to_ecef({escort.station_m.x, 0.0, -escort.station_m.y}));
    place.height_m = 0.0;
    return {place, carrier.ship.heading_rad()};
}

std::optional<double> escort_height_m(EscortClass kind, double right_m, double back_m) {
    const Shape& ship = shape_of(kind);
    const double forward = ship.length_m / 2.0 - back_m;
    if (!(forward >= 0.0 && forward <= ship.length_m) ||
        std::abs(right_m) > half_beam_m(ship, forward, 1.0)) {
        return std::nullopt;
    }
    double height = deck_height_m(ship, forward);
    for (const Block& block : ship.blocks) {
        if (forward >= block.aft_m && forward <= block.fore_m && std::abs(right_m) <= block.half_width_m) {
            height = std::max(height, block.top_m);
        }
    }
    return height;
}

core::MeshData escort_mesh(const Escort& escort) {
    const Shape& ship = shape_of(escort.kind);
    core::MeshData mesh;
    add_hull(mesh, ship);
    for (const Block& block : ship.blocks) {
        add_block(mesh, ship, block);
    }
    for (const Spar& spar : ship.spars) {
        add_spar(mesh, ship, spar);
    }
    for (const RadarFace& radar : ship.radars) {
        add_radar(mesh, ship, radar);
    }
    add_windows(mesh, ship);
    add_landing_marks(mesh, ship);
    add_number(mesh, ship, escort.number);
    return mesh;
}

core::MeshData escort_wake(EscortClass kind) {
    const Shape& ship = shape_of(kind);
    // Estimated.
    return wake_mesh({.length_m = ship.length_m,
                      .stern_m = 0.5,
                      .half_beam_m = [&ship](double forward_m) { return half_beam_m(ship, forward_m, 0.0); },
                      .reach_m = 900.0,
                      .width_m = 0.42 * ship.beam_m,
                      .fade_m = 200.0,
                      .bow_wave_m = 300.0,
                      .bow_wave_from = ship.rake_m + 2.0});
}

core::MeshData escort_lights(EscortClass kind) {
    // Estimated.
    constexpr double kMastheadCd = 100.0;
    constexpr double kSternCd = 30.0;
    const Shape& ship = shape_of(kind);
    core::MeshData mesh;
    const auto add = [&](AirportLight::Color color, const glm::dvec3& place, double intensity_cd) {
        const AirportLight light{color,
                                 AirportLight::Beam::kAllRound,
                                 at(ship, place.x, place.y, place.z),
                                 {0.0, 1.0, 0.0},
                                 intensity_cd};
        add_light(mesh, light, light.position_m, light.axis);
    };
    add(AirportLight::Color::kWhite, ship.masthead, kMastheadCd);
    add(AirportLight::Color::kWhite, {0.0, deck_height_m(ship, 0.0) + 0.5, -0.3}, kSternCd);
    return mesh;
}

} // namespace circuit::world
