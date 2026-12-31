#include "world/terrain_surface.h"
#include "world/terrain_tiles.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <random>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using world::kTileCells;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

/// Distance along a ray to a triangle, or a negative number if it misses (Moeller and Trumbore, 1997).
double hit(const glm::dvec3& origin, const glm::dvec3& direction, const glm::dvec3& a, const glm::dvec3& b,
           const glm::dvec3& c) {
    const glm::dvec3 p = glm::cross(direction, c - a);
    const double determinant = glm::dot(b - a, p);
    if (std::abs(determinant) < 1e-9) {
        return -1.0;
    }
    const glm::dvec3 t = (origin - a) / determinant;
    const double u = glm::dot(t, p);
    const glm::dvec3 q = glm::cross(t, b - a);
    const double v = glm::dot(direction, q);
    constexpr double kEdge = 1e-6; // Rays through an edge must not slip between its triangles.
    return u >= -kEdge && v >= -kEdge && u + v <= 1.0 + kEdge ? glm::dot(c - a, q) : -1.0;
}

} // namespace

TEST_CASE("Wheels and picture agree on the ground", "[world][terrain]") {
    // Rays down onto the drawn 32-bit meshes, against the surface query. T4 allows 5 cm at 100,000 points.
    const world::TerrainSurface surface(terrain());
    std::mt19937 random(20'261'230); // NOLINT(bugprone-random-generator-seed): the same places every time.
    const auto uniform = [&random] { return static_cast<double>(random()) / 4294967296.0; };
    constexpr double kSize = std::numbers::pi / (1 << world::kFinestTileLevel);
    double worst_m = 0.0;
    int missed = 0;
    for (int t = 0; t < 100; ++t) {
        const auto somewhere =
            world::geodetic_from_map({uniform() * world::kMapSizeKm.x, uniform() * world::kMapSizeKm.y}, 0.0);
        const double longitude = std::remainder(somewhere.longitude_rad, 2.0 * std::numbers::pi);
        const world::TileKey key{world::kFinestTileLevel,
                                 static_cast<int>((longitude + std::numbers::pi) / kSize),
                                 static_cast<int>((std::numbers::pi / 2.0 - somewhere.latitude_rad) / kSize)};
        const auto tile = world::build_tile(terrain(), key);
        for (int k = 0; k < 1000; ++k) {
            const double u = uniform();
            const double v = uniform();
            const simulation::GeodeticPosition above{std::numbers::pi / 2.0 - (key.row + v) * kSize,
                                                     (key.column + u) * kSize - std::numbers::pi, 5'000.0};
            const glm::dvec3 origin = simulation::ecef_from_geodetic(above) - tile.centre_ecef_m;
            const glm::dvec3 down = simulation::LocalFrame(above).vector_to_ecef({0.0, -1.0, 0.0});
            const auto cell = static_cast<std::size_t>(v * kTileCells) * kTileCells +
                              static_cast<std::size_t>(u * kTileCells);
            double distance = -1.0;
            for (std::size_t i = 6 * cell; i < 6 * cell + 6; i += 3) {
                const auto corner = [&](std::size_t n) {
                    return glm::dvec3(tile.mesh.positions[tile.mesh.indices[i + n]]);
                };
                distance = std::max(distance, hit(origin, down, corner(0), corner(1), corner(2)));
            }
            if (distance < 0.0) {
                ++missed; // On the border of a cell; counted, not hidden.
                continue;
            }
            worst_m = std::max(worst_m, std::abs(5'000.0 - distance - surface.sample(above).height_m));
        }
    }
    CHECK(missed < 10);
    CHECK(worst_m < 0.05);
    CHECK(worst_m < 1e-3); // What 32-bit positions allow.
}

TEST_CASE("The normal of the ground follows its slope", "[world][terrain]") {
    const world::TerrainSurface surface(terrain());
    const auto middle = world::geodetic_from_map({60.0, 420.0}, 0.0);
    const auto sample = surface.sample(middle);
    const simulation::LocalFrame frame(middle);
    const glm::dvec3 normal = frame.vector_to_local(sample.normal_ecef);
    CHECK_THAT(glm::length(normal), WithinAbs(1.0, 1e-12));
    CHECK(normal.y > 0.0);
    // Half a metre east, on the same triangle: height changes by -normal.x / normal.y for each metre.
    const auto beside = world::geodetic_from_map({60.0005, 420.0}, 0.0);
    CHECK_THAT(surface.sample(beside).height_m - sample.height_m,
               WithinAbs(-0.5 * normal.x / normal.y, 1e-3));
    CHECK(std::abs(normal.x) + std::abs(normal.z) > 0.01); // Hills, or this proves nothing.
}

TEST_CASE("Runways, land and sea are told apart", "[world][terrain]") {
    using simulation::SurfaceKind;
    const world::TerrainSurface surface(terrain());
    for (const world::Airfield& field : terrain().airfields()) {
        CAPTURE(field.ident);
        const glm::dvec2 along(std::sin(field.heading_rad), -std::cos(field.heading_rad));
        const glm::dvec2 right(-along.y, along.x);
        const auto at = [&](double forward_m, double right_m) {
            return surface.sample(world::geodetic_from_map(
                field.centre_km + (along * forward_m + right * right_m) / 1000.0, 0.0));
        };
        CHECK(at(0.0, 0.0).kind == SurfaceKind::kRunway);
        CHECK(at(field.length_m / 2.0 - 1.0, field.runway_width_m() / 2.0 - 0.5).kind ==
              SurfaceKind::kRunway);
        CHECK(at(field.length_m / 2.0 + 1.0, 0.0).kind == SurfaceKind::kTerrain);
        CHECK(at(0.0, -field.runway_width_m() / 2.0 - 0.5).kind == SurfaceKind::kTerrain);
        CHECK_THAT(at(0.0, 0.0).height_m, WithinAbs(field.elevation_m, 0.02));
    }
    CHECK(surface.sample(world::geodetic_from_map({536.0, 600.0}, 0.0)).kind == SurfaceKind::kWater);
}

TEST_CASE("The ground has an answer at the poles and the date line", "[world][terrain]") {
    const world::TerrainSurface surface(terrain());
    constexpr double kPi = std::numbers::pi;
    for (const auto& position : {simulation::GeodeticPosition{kPi / 2.0, 0.3, 0.0},
                                 {-kPi / 2.0, -2.0, 0.0},
                                 {0.1, kPi, 0.0},
                                 {0.1, -kPi, 0.0},
                                 {0.1, 3.0 * kPi, 0.0},
                                 {0.1, -kPi - 1e-9, 0.0}}) {
        CAPTURE(position.latitude_rad, position.longitude_rad);
        const auto sample = surface.sample(position);
        CHECK_THAT(sample.height_m, WithinAbs(0.0, 0.001));
        CHECK(sample.kind == simulation::SurfaceKind::kWater);
        CHECK_THAT(glm::length(sample.normal_ecef), WithinAbs(1.0, 1e-9));
    }
}
