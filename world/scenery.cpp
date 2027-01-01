#include "world/scenery.h"

#include "world/airport_layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <numbers>
#include <optional>

namespace circuit::world {
namespace {

constexpr double kPi = std::numbers::pi;

// --- The same as in shaders/noise.glsl and shaders/terrain.mat, in the same precision. ---

constexpr float kPeriodM = 4096.0F;
constexpr double kBlockM = 512.0;

float hash(const glm::vec2& cell) {
    glm::vec3 p = glm::fract(glm::vec3(cell.x, cell.y, cell.x) * 0.1031F);
    p += glm::dot(p, glm::vec3(p.y, p.z, p.x) + 33.33F);
    return glm::fract((p.x + p.y) * p.z);
}

/// `metres` may be anywhere; the pattern repeats.
float pattern(const glm::dvec2& metres, float size) {
    const float period = kPeriodM / size;
    const glm::vec2 position(glm::mod(metres, static_cast<double>(kPeriodM)) / static_cast<double>(size));
    const glm::vec2 cell = glm::floor(position);
    glm::vec2 f = position - cell;
    f = f * f * (3.0F - 2.0F * f);
    const glm::vec2 low = glm::mod(cell, period);
    const glm::vec2 high = glm::mod(cell + 1.0F, period);
    return glm::mix(glm::mix(hash(low), hash({high.x, low.y}), f.x),
                    glm::mix(hash({low.x, high.y}), hash(high), f.x), f.y);
}

glm::dvec2 bend(const glm::dvec2& metres) {
    return 50.0 * (glm::dvec2(pattern(metres, 256.0F), pattern(metres + 1024.0, 256.0F)) - 0.5);
}

/// Where the ground has what stands at `bent` in the plan of fields and roads.
glm::dvec2 from_plan(const glm::dvec2& bent) {
    glm::dvec2 metres = bent;
    for (int i = 0; i < 6; ++i) { // The bend changes by at most 0.3 m per metre, so this settles quickly.
        metres = bent - bend(metres);
    }
    return metres;
}

// --- Chance ---

std::uint32_t scramble(std::uint32_t h) {
    h = (h ^ (h >> 16U)) * 0x7FEB352DU;
    h = (h ^ (h >> 15U)) * 0x846CA68BU;
    return h ^ (h >> 16U);
}

/// Numbers that depend only on where a thing is, so that every tile makes the same of it.
class Chance {
public:
    Chance(const glm::dvec2& whole, std::uint32_t seed)
        : state_(scramble(static_cast<std::uint32_t>(static_cast<std::int64_t>(whole.x)) * 0x9E3779B1U ^
                          scramble(static_cast<std::uint32_t>(static_cast<std::int64_t>(whole.y)) +
                                   seed * 0x85EBCA77U))) {}

    /// 0 to 1.
    double next() {
        state_ += 0x9E3779B9U;
        return static_cast<double>(scramble(state_)) / 4294967296.0;
    }
    double between(double low, double high) { return low + (high - low) * next(); }

private:
    std::uint32_t state_;
};

// --- Shapes ---

struct Color {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double glow = 0.0; ///< A lit window at night. 1: leaves.

    Color operator*(double k) const { return {r * k, g * k, b * k, glow}; }
};

/// The square root, because most colours here are dark and eight bits are few.
glm::u8vec4 encoded(const Color& color) {
    const auto byte = [](double value) {
        return static_cast<std::uint8_t>(std::lround(255.0 * std::clamp(value, 0.0, 1.0)));
    };
    return {byte(std::sqrt(color.r)), byte(std::sqrt(color.g)), byte(std::sqrt(color.b)), byte(color.glow)};
}

/// Linear colours, estimated by eye from pictures of farmland.
constexpr Color kBroadleaf{0.058, 0.090, 0.028, 1.0};
constexpr Color kConifer{0.032, 0.058, 0.030, 1.0};
constexpr Color kWindow{0.30, 0.24, 0.12, 0.5};
constexpr std::array<Color, 4> kWalls{
    {{0.55, 0.52, 0.45}, {0.48, 0.42, 0.33}, {0.60, 0.59, 0.56}, {0.30, 0.16, 0.11}}};
constexpr std::array<Color, 3> kRoofs{{{0.26, 0.095, 0.055}, {0.19, 0.085, 0.055}, {0.085, 0.085, 0.09}}};

/// Puts things on the ground of one tile.
class Site {
public:
    Site(const TerrainFunction& terrain, const SceneryGround& ground)
        : ground_(ground), north_(glm::cross(ground.up, ground.east)) {
        const glm::dvec2 middle = map_place(ground.north_west_m + extent_m() / 2.0);
        for (const Airfield& airfield : terrain.airfields()) {
            if (glm::distance(airfield.centre_km, middle) < 12.0) {
                airfields_.push_back(&airfield);
            }
        }
    }

    glm::dvec2 extent_m() const { return ground_.cell_m * static_cast<double>(ground_.cells); }

    struct Place {
        glm::vec3 foot{0.0F};
        double forest = 0.0; ///< As drawn: 0 to 1.
        double sand = 0.0;
        double level = 1.0; ///< Cosine of the slope.
        GroundPattern pattern;
    };

    /// None outside the tile, on water and snow, on rock and at airports.
    std::optional<Place> at(const glm::dvec2& place_m) const {
        const glm::dvec2 cells = (place_m - ground_.north_west_m) / ground_.cell_m;
        const glm::dvec2 cell = glm::floor(cells);
        if (cell.x < 0.0 || cell.y < 0.0 || cell.x >= ground_.cells || cell.y >= ground_.cells) {
            return std::nullopt;
        }
        const glm::vec2 f(cells - cell);
        const std::size_t side = static_cast<std::size_t>(ground_.cells) + 1;
        const std::size_t nw = static_cast<std::size_t>(cell.y) * side + static_cast<std::size_t>(cell.x);
        // On the two triangles that build_tile() draws.
        const bool first = f.x + f.y <= 1.0F;
        const std::array<std::size_t, 3> corners =
            first ? std::array{nw, nw + 1, nw + side} : std::array{nw + side + 1, nw + side, nw + 1};
        const glm::vec2 along = first ? f : 1.0F - f;
        const glm::vec3 weights(1.0F - along.x - along.y, along.x, along.y);
        Place place;
        glm::vec4 cover(0.0F);
        glm::vec3 normal(0.0F);
        for (int k = 0; k < 3; ++k) {
            const std::size_t corner = corners.at(static_cast<std::size_t>(k));
            place.foot += ground_.mesh->positions[corner] * weights[k];
            normal += ground_.mesh->normals[corner] * weights[k];
            cover += glm::vec4(ground_.mesh->colors[corner]) / 255.0F * weights[k];
        }
        place.level = glm::dot(glm::normalize(normal), ground_.up);
        if (cover.a > 0.02F || cover.b > 0.4F || place.level < 0.86 || at_airport(place_m)) {
            return std::nullopt;
        }
        place.pattern = ground_pattern(place_m);
        place.forest = glm::smoothstep(0.35, 0.65, static_cast<double>(cover.r) + place.pattern.wander * 0.9);
        place.sand = glm::smoothstep(0.3, 0.7, static_cast<double>(cover.g) + place.pattern.wander * 0.5);
        return place;
    }

    enum class Crown { kCone, kSimple, kRound };
    /// A tree that stands alone deserves a round crown; in a wood nobody sees the difference. At most 8
    /// `sides`.
    void tree(const glm::vec3& foot, double height_m, double radius_m, Crown crown, int sides, Color color,
              Chance& chance) {
        const double turn = chance.next() * 2.0 * kPi;
        const Color shade = color * 0.6; // Little light reaches the lower branches.
        std::array<double, 8> reach{};   // No crown is quite round.
        for (double& share : reach) {
            share = chance.between(0.85, 1.15);
        }
        const auto ring = [&](double up_m, double out_m, float lift, const Color& paint) {
            const auto start = static_cast<std::uint32_t>(mesh_.positions.size());
            for (int i = 0; i < sides; ++i) {
                const double angle = turn + 2.0 * kPi * i / sides;
                const glm::vec3 out = ground_.east * static_cast<float>(std::cos(angle)) +
                                      north_ * static_cast<float>(std::sin(angle));
                vertex(foot + ground_.up * static_cast<float>(up_m) +
                           out * static_cast<float>(out_m * reach.at(static_cast<std::size_t>(i))),
                       glm::normalize(out + ground_.up * lift), paint);
            }
            return start;
        };
        const auto apex = [&](std::uint32_t start) {
            const auto top = static_cast<std::uint32_t>(mesh_.positions.size());
            vertex(foot + ground_.up * static_cast<float>(height_m), ground_.up, color * 1.15);
            for (int i = 0; i < sides; ++i) {
                triangle(start + static_cast<std::uint32_t>(i),
                         start + static_cast<std::uint32_t>((i + 1) % sides), top);
            }
        };
        if (crown == Crown::kCone) {
            apex(ring(height_m * 0.08, radius_m, 0.9F, shade));
            return;
        }
        const auto join = [&](std::uint32_t low, std::uint32_t high) {
            for (int i = 0; i < sides; ++i) {
                const auto a = static_cast<std::uint32_t>(i);
                const auto b = static_cast<std::uint32_t>((i + 1) % sides);
                triangle(low + a, low + b, high + a);
                triangle(low + b, high + b, high + a);
            }
            return high;
        };
        const std::uint32_t low =
            ring(height_m * 0.08, radius_m * (crown == Crown::kRound ? 0.6 : 0.9), 0.5F, shade);
        std::uint32_t last = join(low, ring(height_m * 0.45, radius_m, 1.0F, color * 0.85));
        if (crown == Crown::kRound) {
            last = join(last, ring(height_m * 0.82, radius_m * 0.72, 2.0F, color));
        }
        apex(last);
    }

    /// Walls under a ridged roof. `along` is a unit vector on the map, east and south, in which the ridge
    /// runs.
    void house(const glm::vec3& foot, const glm::dvec2& along, const glm::dvec2& half_m, double eaves_m,
               double ridge_m, const Color& wall, const Color& roof, bool lit) {
        const glm::vec3 x = ground_.east * static_cast<float>(along.x) - north_ * static_cast<float>(along.y);
        const glm::vec3 z = glm::cross(x, ground_.up);
        const auto corner = [&](double right, double up, double back) {
            return foot + x * static_cast<float>(right * half_m.x) + ground_.up * static_cast<float>(up) +
                   z * static_cast<float>(back * half_m.y);
        };
        constexpr double kSunkM = -2.5; // So that no wall ends above a slope.
        for (const double side : {1.0, -1.0}) {
            face({corner(-side, kSunkM, side), corner(side, kSunkM, side), corner(side, eaves_m, side),
                  corner(-side, eaves_m, side)},
                 wall);
            face({corner(side, kSunkM, side), corner(side, kSunkM, -side), corner(side, eaves_m, -side),
                  corner(side, eaves_m, side)},
                 wall);
            const auto gable = static_cast<std::uint32_t>(mesh_.positions.size());
            const glm::vec3 out = x * static_cast<float>(side);
            vertex(corner(side, eaves_m, side), out, wall);
            vertex(corner(side, eaves_m, -side), out, wall);
            vertex(corner(side, ridge_m, 0.0), out, wall);
            triangle(gable, gable + 1, gable + 2);
            // The roof stands out a little.
            const double drop = (ridge_m - eaves_m) * 0.12;
            face({corner(-side * 1.06, eaves_m - drop, side * 1.12),
                  corner(side * 1.06, eaves_m - drop, side * 1.12), corner(side * 1.06, ridge_m, 0.0),
                  corner(-side * 1.06, ridge_m, 0.0)},
                 roof);
            if (lit) {
                // A band of windows, a hand's breadth before the wall.
                const double out_z = side * (1.0 + 0.08 / half_m.y);
                face({corner(-side * 0.7, 1.0, out_z), corner(side * 0.7, 1.0, out_z),
                      corner(side * 0.7, 2.1, out_z), corner(-side * 0.7, 2.1, out_z)},
                     kWindow);
            }
        }
    }

    core::MeshData take() { return std::move(mesh_); }

private:
    static glm::dvec2 map_place(const glm::dvec2& place_m) {
        // 180 W is 30 degrees west of the map's middle, the pole 90 degrees north of it.
        return place_m / 1000.0 + kMapSizeKm / 2.0 - glm::dvec2(30.0 * 111.31949, 90.0 * 110.57428);
    }

    bool at_airport(const glm::dvec2& place_m) const {
        const MapPositionKm place = map_place(place_m);
        return std::ranges::any_of(airfields_, [&](const Airfield* airfield) {
            // Runway, apron and hangars (405 m out) with some room, and 930 m of approach lights.
            const FieldPositionM on_field = glm::abs(field_from_map(*airfield, place));
            return (on_field.x < 560.0 && on_field.y < airfield->length_m / 2.0 + 300.0) ||
                   (on_field.x < 150.0 && on_field.y < airfield->length_m / 2.0 + 1300.0);
        });
    }

    void vertex(const glm::vec3& position, const glm::vec3& normal, const Color& color) {
        mesh_.positions.push_back(position);
        mesh_.normals.push_back(normal);
        mesh_.colors.push_back(encoded(color));
    }
    void triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        mesh_.indices.insert(mesh_.indices.end(), {a, b, c});
    }
    void face(const std::array<glm::vec3, 4>& corners, const Color& color) {
        const auto first = static_cast<std::uint32_t>(mesh_.positions.size());
        const glm::vec3 normal = glm::normalize(glm::cross(corners[1] - corners[0], corners[3] - corners[0]));
        for (const glm::vec3& corner : corners) {
            vertex(corner, normal, color);
        }
        triangle(first, first + 1, first + 2);
        triangle(first, first + 2, first + 3);
    }

    SceneryGround ground_;
    glm::vec3 north_;
    std::vector<const Airfield*> airfields_;
    core::MeshData mesh_;
};

constexpr double kRoadClearM = 15.0; ///< The widest crown reaches 11 m.

/// Woods, and single trees on open ground.
void add_trees(Site& site, const SceneryGround& ground) {
    // A wood has a tree every 16 m. Farther away one crown stands for several.
    const double scale = std::exp2(14 - ground.level);
    const double spacing = 16.0 * scale;
    const glm::dvec2 from = glm::floor(ground.north_west_m / spacing) - 1.0;
    const glm::dvec2 to = glm::ceil((ground.north_west_m + site.extent_m()) / spacing);
    const bool near = ground.level >= 14;
    glm::dvec2 cell;
    for (cell.y = from.y; cell.y <= to.y; cell.y += 1.0) {
        for (cell.x = from.x; cell.x <= to.x; cell.x += 1.0) {
            Chance chance(cell, static_cast<std::uint32_t>(ground.level));
            const glm::dvec2 jitter(chance.next(), chance.next());
            const double luck = chance.next();
            const auto place = site.at((cell + jitter) * spacing);
            if (!place || place->pattern.road_m < kRoadClearM * scale) {
                continue;
            }
            const double open =
                near ? 0.012 * (1.0 - place->sand) * (1.0 - 0.8 * place->pattern.farmed) : 0.0;
            if (luck > std::max(place->forest - 0.05, open)) {
                continue;
            }
            const bool pointed = chance.next() < 0.35;
            const double height = chance.between(9.0, 17.0) * (pointed ? 1.15 : 1.0);
            const double radius = (near ? chance.between(0.42, 0.60) : chance.between(0.55, 0.75)) * spacing *
                                  (pointed ? 0.8 : 1.0);
            const double tint = chance.between(0.7, 1.35);
            const bool wood = place->forest > 0.3;
            const Site::Crown crown = pointed || !near ? Site::Crown::kCone
                                      : wood           ? Site::Crown::kSimple
                                                       : Site::Crown::kRound;
            site.tree(place->foot, height, wood ? radius : std::min(radius, 6.0), crown,
                      near ? (wood ? 5 : 7) : 4, (pointed ? kConifer : kBroadleaf) * tint, chance);
        }
    }
}

void add_hedges(Site& site, const SceneryGround& ground) {
    for (const HedgePiece& piece : hedges(ground.north_west_m, ground.north_west_m + site.extent_m())) {
        Chance chance(glm::round(piece.from_m * 4.0), 3);
        constexpr int kBushes = 5;
        for (int i = 0; i < kBushes; ++i) {
            const double along = (i + chance.next()) / kBushes;
            const double luck = chance.next();
            const auto place = site.at(glm::mix(piece.from_m, piece.to_m, along));
            if (!place || place->pattern.farmed < 0.5 || place->forest > 0.5 || place->sand > 0.5 ||
                place->level < 0.99 || place->pattern.road_m < kRoadClearM) {
                continue;
            }
            const bool tree = luck < 0.10;
            const double height = tree ? chance.between(8.0, 14.0) : chance.between(2.0, 4.0);
            const double radius = tree ? chance.between(3.5, 6.0) : chance.between(2.6, 4.2);
            if (tree || luck < 0.9) {
                site.tree(place->foot, height, radius, tree ? Site::Crown::kRound : Site::Crown::kSimple,
                          tree ? 7 : 5, kBroadleaf * chance.between(0.6, 1.1), chance);
            }
        }
    }
}

/// A house whose place and direction are given in the plan of the fields, which the ground bends.
void add_house(Site& site, const glm::dvec2& plan_m, const glm::dvec2& plan_along, Chance& chance,
               bool barn) {
    const glm::dvec2 half = barn ? glm::dvec2(chance.between(11.0, 19.0), chance.between(5.5, 8.0))
                                 : glm::dvec2(chance.between(5.0, 8.0), chance.between(3.8, 5.0));
    const double eaves = barn ? chance.between(4.5, 6.0) : chance.between(3.0, 6.0);
    const double ridge = eaves + half.y * chance.between(0.55, 0.95);
    const auto wall = static_cast<std::size_t>(chance.next() * kWalls.size());
    const auto roof = static_cast<std::size_t>(chance.next() * kRoofs.size());
    const bool lit = !barn && chance.next() < 0.7;
    const glm::dvec2 middle = from_plan(plan_m);
    const auto place = site.at(middle);
    if (!place || place->forest > 0.6 || place->level < 0.985) {
        return;
    }
    const glm::dvec2 along = glm::normalize(from_plan(plan_m + plan_along * 10.0) - middle);
    site.house(place->foot, along, half, eaves, ridge, kWalls.at(wall) * chance.between(0.8, 1.1),
               (barn ? kRoofs.at(2) : kRoofs.at(roof)) * chance.between(0.8, 1.2), lit);
}

/// Houses along the roads at some of their crossings, and lone farms between the fields.
void add_settlements(Site& site, const SceneryGround& ground) {
    const glm::dvec2 from = glm::floor(ground.north_west_m / kBlockM) - 1.0;
    const glm::dvec2 to = glm::floor((ground.north_west_m + site.extent_m()) / kBlockM) + 1.0;
    glm::dvec2 block;
    for (block.y = from.y; block.y <= to.y; block.y += 1.0) {
        for (block.x = from.x; block.x <= to.x; block.x += 1.0) {
            Chance chance(block, 77);
            const glm::dvec2 corner = block * kBlockM;
            const bool crossing = std::fmod(block.x, 8.0) == 0.0 && std::fmod(block.y, 4.0) == 0.0;
            if (crossing && chance.next() < 0.75) {
                const double reach = chance.between(120.0, 420.0);
                for (const glm::dvec2& arm : {glm::dvec2(1.0, 0.0), glm::dvec2(-1.0, 0.0),
                                              glm::dvec2(0.0, 1.0), glm::dvec2(0.0, -1.0)}) {
                    const glm::dvec2 aside(-arm.y, arm.x);
                    for (int i = 0; 38.0 + 27.0 * i < reach; ++i) {
                        const double along = 38.0 + 27.0 * i;
                        for (const double side : {-1.0, 1.0}) {
                            if (chance.next() < 0.85) {
                                add_house(site,
                                          corner + arm * (along + chance.between(-4.0, 4.0)) +
                                              aside * side * chance.between(15.0, 20.0),
                                          arm, chance, false);
                            }
                            if (along > 80.0 && along < 0.6 * reach && chance.next() < 0.5) {
                                add_house(site,
                                          corner + arm * along + aside * side * chance.between(42.0, 55.0),
                                          chance.next() < 0.5 ? arm : aside, chance, chance.next() < 0.2);
                            }
                        }
                    }
                }
                // The church, with its tower at the western end.
                const glm::dvec2 yard = corner + glm::dvec2(-34.0, 34.0);
                if (const auto place = site.at(from_plan(yard)); place && place->forest < 0.6) {
                    site.house(place->foot, {1.0, 0.0}, {12.0, 5.0}, 7.0, 13.0, kWalls[2], kRoofs[2], false);
                }
                if (const auto place = site.at(from_plan(yard) - glm::dvec2(15.0, 0.0));
                    place && place->forest < 0.6) {
                    site.house(place->foot, {1.0, 0.0}, {3.2, 3.2}, 18.0, 27.0, kWalls[2], kRoofs[2], false);
                }
            } else if (chance.next() < 0.28) {
                // Beside the hedge at the block's corner.
                const glm::dvec2 yard =
                    corner + glm::dvec2(chance.between(35.0, 60.0), chance.between(35.0, 60.0));
                const auto place = site.at(from_plan(yard));
                const auto farmed = ground_pattern(from_plan(yard)).farmed;
                if (farmed > 0.5 && (!place || place->sand < 0.5)) {
                    add_house(site, yard, {1.0, 0.0}, chance, false);
                    add_house(site, yard + glm::dvec2(6.0, 32.0), {1.0, 0.0}, chance, true);
                    add_house(site, yard + glm::dvec2(38.0, 12.0), {0.0, 1.0}, chance, true);
                }
            }
        }
    }
}

} // namespace

GroundPattern ground_pattern(const glm::dvec2& place_m) {
    GroundPattern result;
    result.wander = 0.5 * static_cast<double>(pattern(place_m, 32.0F)) +
                    0.5 * static_cast<double>(pattern(place_m, 128.0F)) - 0.5;
    result.farmed = glm::smoothstep(0.38, 0.52, static_cast<double>(pattern(place_m, 1024.0F)));
    // Roads follow every eighth line between blocks from north to south, every fourth from west to east.
    const glm::dvec2 spacing(8.0 * kBlockM, 4.0 * kBlockM);
    const glm::dvec2 lines = (place_m + bend(place_m)) / spacing;
    const glm::dvec2 away = glm::abs(lines - glm::round(lines)) * spacing;
    result.road_m = std::min(away.x, away.y);
    return result;
}

std::vector<HedgePiece> hedges(const glm::dvec2& north_west_m, const glm::dvec2& south_east_m) {
    std::vector<HedgePiece> pieces;
    const auto line = [&](const glm::dvec2& from, const glm::dvec2& to) {
        const int count = static_cast<int>(std::ceil(glm::distance(from, to) / 32.0));
        glm::dvec2 before = from_plan(from);
        for (int i = 1; i <= count; ++i) {
            const glm::dvec2 next = from_plan(glm::mix(from, to, static_cast<double>(i) / count));
            const glm::dvec2 middle = (before + next) / 2.0;
            if (glm::all(glm::greaterThanEqual(middle, north_west_m)) &&
                glm::all(glm::lessThan(middle, south_east_m))) {
                pieces.push_back({before, next});
            }
            before = next;
        }
    };
    // The bend moves a place by 25 m at most, so blocks beside the rectangle may reach into it.
    const glm::dvec2 first = glm::floor((north_west_m - 25.0) / kBlockM);
    const glm::dvec2 last = glm::floor((south_east_m + 25.0) / kBlockM);
    glm::dvec2 block;
    for (block.y = first.y; block.y <= last.y; block.y += 1.0) {
        for (block.x = first.x; block.x <= last.x; block.x += 1.0) {
            const glm::vec2 wrapped(glm::mod(block, 8.0));
            const bool turned = hash(wrapped + 41.0F) > 0.5F;
            const auto at = [&](double x, double y) {
                return (block + (turned ? glm::dvec2(y, x) : glm::dvec2(x, y))) * kBlockM;
            };
            const double cuts = 1.0 + std::floor(static_cast<double>(hash(wrapped + 17.0F) * 3.99F));
            const double middle = glm::mix(0.3, 0.7, static_cast<double>(hash(wrapped + 71.0F)));
            line(block * kBlockM, (block + glm::dvec2(1.0, 0.0)) * kBlockM);
            line(block * kBlockM, (block + glm::dvec2(0.0, 1.0)) * kBlockM);
            line(at(0.0, middle), at(1.0, middle));
            for (int cut = 1; cut < static_cast<int>(cuts); ++cut) {
                line(at(cut / cuts, 0.0), at(cut / cuts, 1.0));
            }
        }
    }
    return pieces;
}

core::MeshData build_scenery(const TerrainFunction& terrain, const SceneryGround& ground) {
    Site site(terrain, ground);
    add_trees(site, ground);
    if (ground.level >= 14) {
        add_hedges(site, ground);
    }
    add_settlements(site, ground);
    return site.take();
}

} // namespace circuit::world
