// Port of theater/map.rs of the Rust simulator (https://github.com/TanmayDabhade/flightsim, commit 42b3ad2).
// docs/reference/WORLD_GENERATION.md explains every step and number.
#include "world/terrain_function.h"

#include "engine/core/file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
#include <locale>
#include <numbers>
#include <optional>
#include <sstream>
#include <utility>

namespace circuit::world {
namespace {

constexpr double kCentreLongitudeDeg = -150.0;
constexpr double kKmPerDegreeLongitude =
    111.31949; ///< At the equator, and by definition of the map everywhere.
constexpr double kKmPerDegreeLatitude = 110.57428;

constexpr glm::dvec2 kStraitCornerKm{416.0, 336.0};
constexpr glm::dvec2 kStraitSizeKm{192.0, 160.0};

double smoothstep(double from, double to, double x) {
    const double t = std::clamp((x - from) / (to - from), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

/// `i` and `j` wrap modulo 2^32.
std::uint32_t hash(std::int64_t i, std::int64_t j, std::uint32_t seed) {
    std::uint32_t h = (static_cast<std::uint32_t>(i) * 0x9E3779B1U) ^
                      (static_cast<std::uint32_t>(j) * 0x85EBCA77U) ^ (seed * 0xC2B2AE3DU);
    h = (h ^ (h >> 15U)) * 0x2C1B3C6DU;
    h = (h ^ (h >> 12U)) * 0x297A2D39U;
    return h ^ (h >> 15U);
}

/// Gradient noise, about -1 to 1, zero at whole coordinates.
double noise(const glm::dvec2& p, std::uint32_t seed) {
    constexpr double kDiagonal = std::numbers::sqrt2 / 2.0;
    static constexpr std::array<glm::dvec2, 8> kGradients{{{1.0, 0.0},
                                                           {kDiagonal, kDiagonal},
                                                           {0.0, 1.0},
                                                           {-kDiagonal, kDiagonal},
                                                           {-1.0, 0.0},
                                                           {-kDiagonal, -kDiagonal},
                                                           {0.0, -1.0},
                                                           {kDiagonal, -kDiagonal}}};
    const glm::dvec2 cell = glm::floor(p);
    const glm::dvec2 offset = p - cell;
    const auto corner = [&](int right, int down) {
        const std::uint32_t h =
            hash(static_cast<std::int64_t>(cell.x) + right, static_cast<std::int64_t>(cell.y) + down, seed);
        return glm::dot(kGradients[h >> 29U], offset - glm::dvec2(right, down));
    };
    const glm::dvec2 fade = offset * offset * offset * (offset * (offset * 6.0 - 15.0) + 10.0);
    return 1.4 * glm::mix(glm::mix(corner(0, 0), corner(1, 0), fade.x),
                          glm::mix(corner(0, 1), corner(1, 1), fade.x), fade.y);
}

/// Doubles the frequency and turns the grid, so octaves do not line up.
glm::dvec2 next_octave(const glm::dvec2& p) {
    return {1.6 * p.x + 1.2 * p.y, 1.6 * p.y - 1.2 * p.x};
}

/// Rolling shapes, about -1 to 1.
double rolling(glm::dvec2 p, int octaves, std::uint32_t seed) {
    double total = 0.0;
    double weight = 0.0;
    double amplitude = 1.0;
    for (int k = 0; k < octaves; ++k) {
        total += noise(p, seed + static_cast<std::uint32_t>(k)) * amplitude;
        weight += amplitude;
        amplitude *= 0.5;
        p = next_octave(p);
    }
    return total / weight;
}

/// Sharp crests, 0 to 1. Detail gathers on the crests of the octave before.
double ridges(glm::dvec2 p, int octaves, std::uint32_t seed) {
    double total = 0.0;
    double weight = 0.0;
    double amplitude = 1.0;
    double previous = 1.0;
    for (int k = 0; k < octaves; ++k) {
        const double fold = 1.0 - std::min(std::abs(noise(p, seed + static_cast<std::uint32_t>(k))), 1.0);
        const double crest = fold * fold;
        total += crest * amplitude * previous;
        weight += amplitude;
        previous = crest;
        amplitude *= 0.5;
        p = next_octave(p);
    }
    return total / weight;
}

/// The lines of a text file, without the '\r' of a Windows checkout.
core::Result<std::vector<std::string>> read_lines(const std::filesystem::path& path) {
    const auto bytes = core::read_file(path);
    if (!bytes) {
        return bytes.error();
    }
    std::istringstream stream(std::string(bytes.value().begin(), bytes.value().end()));
    std::vector<std::string> lines;
    for (std::string line; std::getline(stream, line);) {
        if (line.ends_with('\r')) {
            line.pop_back();
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

std::optional<double> parse_number(const std::string& text) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    double value = 0.0;
    stream >> value;
    if (stream.fail() || !stream.eof() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

} // namespace

MapPositionKm map_from_geodetic(const simulation::GeodeticPosition& position) {
    // The short way round, so 179 E lies west of the map and not 329 degrees east of it.
    const double east_deg = std::remainder(glm::degrees(position.longitude_rad) - kCentreLongitudeDeg, 360.0);
    return {kMapSizeKm.x / 2.0 + east_deg * kKmPerDegreeLongitude,
            kMapSizeKm.y / 2.0 - glm::degrees(position.latitude_rad) * kKmPerDegreeLatitude};
}

simulation::GeodeticPosition geodetic_from_map(const MapPositionKm& position, double height_m) {
    return {glm::radians((kMapSizeKm.y / 2.0 - position.y) / kKmPerDegreeLatitude),
            glm::radians(kCentreLongitudeDeg + (position.x - kMapSizeKm.x / 2.0) / kKmPerDegreeLongitude),
            height_m};
}

void TerrainFunction::Country::add(const Country& other, double weight) {
    land += other.land * weight;
    base_m += other.base_m * weight;
    relief_m += other.relief_m * weight;
    ridged += other.ridged * weight;
    forest += other.forest * weight;
    desert += other.desert * weight;
}

core::Result<TerrainFunction::Map> TerrainFunction::load_map(const std::filesystem::path& path, int columns,
                                                             int rows, const glm::dvec2& size_km) {
    const auto lines = read_lines(path);
    if (!lines) {
        return lines.error();
    }
    const auto country_of = [](char character) -> std::optional<Country> {
        switch (character) { // land, base, relief, ridged, forest, desert
        case '~':
            return Country{-1.0, 0.0, 0.0, 0.0, 0.0, 0.0}; // Deep sea.
        case '-':
            return Country{-0.35, 0.0, 0.0, 0.0, 0.0, 0.0}; // Shallows.
        case '.':
            return Country{0.2, 3.0, 6.0, 0.0, 0.0, 0.2}; // Beach.
        case ',':
            return Country{1.0, 25.0, 60.0, 0.0, 0.15, 0.0}; // Plain.
        case 'f':
            return Country{1.0, 40.0, 110.0, 0.2, 1.0, 0.0}; // Forest.
        case ':':
            return Country{1.0, 50.0, 80.0, 0.1, 0.0, 1.0}; // Desert.
        case 'h':
            return Country{1.0, 150.0, 450.0, 0.6, 0.45, 0.0}; // Hills.
        case '^':
            return Country{1.0, 600.0, 1800.0, 1.0, 0.1, 0.0}; // Mountains.
        default:
            return std::nullopt;
        }
    };
    Map map{columns, rows, size_km / glm::dvec2(columns, rows), {}};
    int found = 0;
    for (std::size_t i = 0; i < lines.value().size(); ++i) {
        const std::string& line = lines.value()[i];
        if (line.empty() || line.starts_with('#')) {
            continue;
        }
        ++found;
        if (line.size() != static_cast<std::size_t>(columns)) {
            return core::Error{std::format("{}:{}: {} characters instead of {}", core::to_utf8(path), i + 1,
                                           line.size(), columns)};
        }
        for (const char character : line) {
            const auto country = country_of(character);
            if (!country) {
                return core::Error{
                    std::format("{}:{}: '{}' is no kind of ground", core::to_utf8(path), i + 1, character)};
            }
            map.cells.push_back(*country);
        }
    }
    if (found != rows) {
        return core::Error{std::format("{}: {} rows instead of {}", core::to_utf8(path), found, rows)};
    }
    return map;
}

core::Result<std::vector<Airfield>> TerrainFunction::load_airfields(const std::filesystem::path& path) {
    const auto lines = read_lines(path);
    if (!lines) {
        return lines.error();
    }
    constexpr std::string_view kHeader =
        "ident,name,x_km,y_km,elevation_m,heading_deg,length_m,stands,apron_side";
    if (lines.value().empty() || lines.value().front() != kHeader) {
        return core::Error{std::format("{}:1: expected '{}'", core::to_utf8(path), kHeader)};
    }
    std::vector<Airfield> airfields;
    for (std::size_t i = 1; i < lines.value().size(); ++i) {
        if (lines.value()[i].empty()) {
            continue;
        }
        std::istringstream stream(lines.value()[i]);
        std::vector<std::string> fields;
        for (std::string field; std::getline(stream, field, ',');) {
            fields.push_back(std::move(field));
        }
        std::array<double, 7> numbers{};
        bool valid = fields.size() == numbers.size() + 2 && !fields[0].empty() && !fields[1].empty();
        for (std::size_t k = 0; valid && k < numbers.size(); ++k) {
            const auto number = parse_number(fields[k + 2]);
            valid = number.has_value();
            numbers[k] = number.value_or(0.0);
        }
        const auto [x, y, elevation, heading_deg, length, stands, side] = numbers;
        valid = valid && x >= 0.0 && x <= kMapSizeKm.x && y >= 0.0 && y <= kMapSizeKm.y &&
                heading_deg >= 0.0 && heading_deg <= 360.0 && length > 0.0 && stands >= 0.0 &&
                stands <= 1000.0 && stands == std::floor(stands) && std::abs(side) == 1.0;
        if (!valid) {
            return core::Error{std::format("{}:{}: not a valid airfield", core::to_utf8(path), i + 1)};
        }
        airfields.push_back({fields[0],
                             fields[1],
                             {x, y},
                             elevation,
                             glm::radians(heading_deg),
                             length,
                             static_cast<int>(stands),
                             static_cast<int>(side)});
    }
    return airfields;
}

core::Result<TerrainFunction> TerrainFunction::load(const std::filesystem::path& folder) {
    auto world = load_map(folder / "world.txt", 128, 56, kMapSizeKm);
    if (!world) {
        return world.error();
    }
    auto strait = load_map(folder / "strait.txt", 96, 40, kStraitSizeKm);
    if (!strait) {
        return strait.error();
    }
    auto airfields = load_airfields(folder / "airfields.txt");
    if (!airfields) {
        return airfields.error();
    }
    TerrainFunction terrain;
    terrain.world_ = std::move(world).value();
    terrain.strait_ = std::move(strait).value();
    terrain.airfields_ = std::move(airfields).value();
    return terrain;
}

TerrainFunction::Country TerrainFunction::Map::sample(const glm::dvec2& position_km) const {
    // A quadratic B-spline: no corners at the edges of cells.
    const glm::dvec2 scaled = position_km / cell_km;
    const glm::dvec2 cell = glm::floor(scaled);
    const glm::dvec2 t = scaled - cell - 0.5;
    const std::array weights{0.5 * (0.5 - t) * (0.5 - t), 0.75 - t * t, 0.5 * (0.5 + t) * (0.5 + t)};
    Country mixed;
    for (int down = 0; down < 3; ++down) {
        const auto row = static_cast<std::size_t>(std::clamp(cell.y + down - 1, 0.0, rows - 1.0));
        for (int right = 0; right < 3; ++right) {
            const auto column = static_cast<std::size_t>(std::clamp(cell.x + right - 1, 0.0, columns - 1.0));
            mixed.add(cells[row * static_cast<std::size_t>(columns) + column],
                      weights[static_cast<std::size_t>(right)].x * weights[static_cast<std::size_t>(down)].y);
        }
    }
    return mixed;
}

bool TerrainFunction::Map::has_land(const glm::dvec2& from_km, const glm::dvec2& to_km) const {
    const glm::dvec2 last(columns - 1.0, rows - 1.0);
    const glm::dvec2 from = glm::clamp(glm::floor(from_km / cell_km) - 1.0, glm::dvec2(0.0), last);
    const glm::dvec2 to = glm::clamp(glm::floor(to_km / cell_km) + 1.0, glm::dvec2(0.0), last);
    for (auto row = static_cast<std::size_t>(from.y); row <= static_cast<std::size_t>(to.y); ++row) {
        for (auto column = static_cast<std::size_t>(from.x); column <= static_cast<std::size_t>(to.x);
             ++column) {
            if (cells[row * static_cast<std::size_t>(columns) + column].land > 0.0) {
                return true;
            }
        }
    }
    return false;
}

bool TerrainFunction::open_sea(const MapPositionKm& north_west, const MapPositionKm& south_east) const {
    // Noise stays within 1.4 * sqrt(1/2) < 1, which bounds how far the warp in country_at() reaches.
    if (north_west.x > kMapSizeKm.x + 18.0 || north_west.y > kMapSizeKm.y + 18.0 || south_east.x < -18.0 ||
        south_east.y < -18.0) {
        return true; // 4 km past the edge plus 14 km of warp, everything has sunk.
    }
    for (const Airfield& airfield : airfields_) { // These raise the ground within 5 km, even from water.
        const glm::dvec2 nearest = glm::clamp(airfield.centre_km, north_west, south_east);
        if (glm::distance(nearest, airfield.centre_km) < 5.0) {
            return false;
        }
    }
    const bool in_strait = south_east.x > kStraitCornerKm.x && south_east.y > kStraitCornerKm.y &&
                           north_west.x < kStraitCornerKm.x + kStraitSizeKm.x &&
                           north_west.y < kStraitCornerKm.y + kStraitSizeKm.y;
    return !world_.has_land(north_west - 9.0, south_east + 9.0) &&
           !(in_strait &&
             strait_.has_land(north_west - kStraitCornerKm - 2.5, south_east - kStraitCornerKm + 2.5));
}

TerrainFunction::Country TerrainFunction::country_at(const MapPositionKm& position) const {
    // Bends the straight borders of the cells into coasts.
    const glm::dvec2 warp(rolling(position / 17.0, 5, 11), rolling(position / 17.0, 5, 23));
    const glm::dvec2 in_strait = position - kStraitCornerKm;
    const double inside_km =
        std::min({in_strait.x, in_strait.y, kStraitSizeKm.x - in_strait.x, kStraitSizeKm.y - in_strait.y});
    const double detail = smoothstep(0.0, 10.0, inside_km);
    Country country;
    if (detail < 1.0) {
        country.add(world_.sample(position + warp * 9.0), 1.0 - detail);
    }
    if (detail > 0.0) {
        country.add(strait_.sample(in_strait + warp * 2.5), detail);
    }
    const double outside_km =
        std::max({-position.x, -position.y, position.x - kMapSizeKm.x, position.y - kMapSizeKm.y});
    country.land = glm::mix(country.land, -1.0, smoothstep(-14.0, 4.0, outside_km + warp.x * 14.0));
    return country;
}

TerrainSample TerrainFunction::at(const MapPositionKm& position) const {
    const Country country = country_at(position);

    // The ground is level at an airfield and stays under a 3 degree approach to it: it may rise 25 m/km where
    // the glide path rises 52.
    double level = 0.0;
    double elevation_m = 0.0;
    double ceiling_m = std::numeric_limits<double>::infinity();
    for (const Airfield& airfield : airfields_) {
        const glm::dvec2 offset = position - airfield.centre_km;
        if (std::abs(offset.x) > 40.0 || std::abs(offset.y) > 40.0) {
            continue;
        }
        const double strength = 1.0 - smoothstep(2.5, 5.0, glm::length(offset));
        if (strength > level) {
            level = strength;
            elevation_m = airfield.elevation_m;
        }
        const glm::dvec2 runway(std::sin(airfield.heading_rad), -std::cos(airfield.heading_rad));
        const double along = std::abs(glm::dot(offset, runway));
        const double across = std::abs(offset.x * runway.y - offset.y * runway.x);
        ceiling_m = std::min(ceiling_m, airfield.elevation_m + 25.0 * std::max(along - 2.0, 0.0) +
                                            150.0 * std::max(along - 18.0, 0.0) +
                                            260.0 * std::max(across - 1.5, 0.0));
    }

    TerrainSample sample;
    sample.forest = country.forest;
    sample.desert = country.desert;
    const double land = glm::mix(country.land, std::max(country.land, 0.8), level);
    if (land <= 0.0) {
        sample.water = true;
        return sample;
    }
    double up_m = 0.0;
    if (country.relief_m > 0.0) {
        const double roll = 0.5 + 0.5 * rolling(position / 9.0, 6, 41);
        const double ridge = country.ridged > 0.0 ? ridges(position / 12.0, 6, 67) : 0.0;
        up_m = country.base_m + country.relief_m * glm::mix(roll, ridge, std::min(country.ridged, 1.0));
    }
    const double natural_m = std::min(land * 40.0, 2.5) + smoothstep(0.0, 0.7, land) * up_m;
    const double reference_m = glm::mix(std::min(natural_m, ceiling_m), elevation_m, level);
    // Our own: small hills about 2.5 km apart. The reference's shapes are 9 km wide, which looks flat from
    // low down. They rise behind the shore, and only upwards, so that no land turns into sea.
    const double swell = 0.5 + 0.5 * rolling(position / 2.6, 4, 131);
    const double hills_m = kHillsM * swell * swell * smoothstep(0.2, 0.9, land) * (1.0 - 0.5 * sample.desert);
    sample.height_m = glm::mix(std::min(natural_m + hills_m, ceiling_m), elevation_m, level);
    sample.hills_m = sample.height_m - reference_m;
    return sample;
}

} // namespace circuit::world
