#include "game/landscape.h"

#include "game/render_anchor.h"
#include "world/airfield.h"
#include "world/airport_buildings.h"
#include "world/airport_layout.h"
#include "world/airport_lights.h"
#include "world/airport_signs.h"
#include "world/scenery.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/trigonometric.hpp>
#include <optional>
#include <span>
#include <utility>

namespace circuit::game {
namespace {

/// Pavement lies this far above the terrain, so the two do not flicker. Wheels sink in by as much, which must
/// stay below the 5 cm allowed between picture and physics.
constexpr double kPavementLayerM = 0.02;
/// Mown grass, between the two.
constexpr double kGrassLayerM = 0.01;

} // namespace

Landscape::Landscape(rendering::Renderer& renderer, const world::TerrainFunction& terrain,
                     rendering::MaterialId terrain_material, rendering::MaterialId scenery_material)
    : renderer_(&renderer), terrain_material_(terrain_material), scenery_material_(scenery_material),
      render_frame_(simulation::GeodeticPosition{}), streamer_(terrain) {}

core::Result<Landscape> Landscape::load(rendering::Renderer& renderer, const core::ResourceStore& resources,
                                        const world::TerrainFunction& terrain) {
    const std::array ground_textures = {
        rendering::MaterialTexture{"colorMap", resources.path("assets/textures/ground_color.jpg"), true},
        rendering::MaterialTexture{"normalMap", resources.path("assets/textures/ground_normal.jpg"), false},
    };
    const auto ground = renderer.load_material(resources.path("shaders/terrain.filamat"), ground_textures);
    if (!ground) {
        return ground.error();
    }
    const auto pavement = renderer.load_material(resources.path("shaders/pavement.filamat"));
    if (!pavement) {
        return pavement.error();
    }
    const auto grass = renderer.load_material(resources.path("shaders/mown_grass.filamat"),
                                              std::span(ground_textures).first(1));
    if (!grass) {
        return grass.error();
    }
    const auto paint = renderer.load_material(resources.path("shaders/paint.filamat"));
    if (!paint) {
        return paint.error();
    }

    const auto light = renderer.load_material(resources.path("shaders/light.filamat"));
    if (!light) {
        return light.error();
    }

    const auto painted = renderer.load_material(resources.path("shaders/painted.filamat"));
    if (!painted) {
        return painted.error();
    }

    const auto scenery = renderer.load_material(resources.path("shaders/scenery.filamat"));
    if (!scenery) {
        return scenery.error();
    }

    Landscape landscape(renderer, terrain, ground.value(), scenery.value());
    for (const world::Airfield& airfield : terrain.airfields()) {
        world::RunwayDefinition runway;
        runway.length_m = airfield.length_m;
        runway.width_m = airfield.runway_width_m();
        runway.designator = world::runway_number(airfield);
        const world::AirfieldMeshes meshes = world::build_airfield(runway);
        const world::AirportLayout layout = world::airport_layout(airfield);
        const core::MeshData taxiways = world::taxiway_mesh(layout, runway.shoulder_width_m);
        core::MeshData grounds = world::grounds_mesh(layout);
        const double desert = terrain.at(airfield.centre_km).desert;
        grounds.colors.assign(grounds.positions.size(),
                              {static_cast<std::uint8_t>(std::lround(255.0 * desert)), 0, 0, 255});
        core::MeshData painted_mesh = world::taxi_markings(layout);
        world::add_arresting_cables(painted_mesh, airfield);
        world::add_signs(painted_mesh, world::airport_signs(airfield, layout));
        world::add_buildings(painted_mesh, world::airport_buildings(airfield));
        world::add_airbase_details(painted_mesh, airfield, layout);
        if (const double offset = world::parallel_runway_m(airfield); offset != 0) {
            // Keep runway-local UVs for the shoulders, seams and tyre rubber.
            for (const auto& [flat, material] : {std::pair{&meshes.pavement, pavement.value()},
                                                 std::pair{&meshes.markings, paint.value()}}) {
                core::MeshData copy = *flat;
                for (auto& vertex : copy.positions)
                    vertex.x += static_cast<float>(offset);
                const auto placed = world::place_on_field(copy, airfield, kPavementLayerM);
                const auto piece = landscape.add(placed.mesh, placed.centre_ecef_m, material);
                if (!piece)
                    return piece.error();
                landscape.airports_.push_back(piece.value());
            }
        }
        for (const auto& [mesh, material] :
             {std::pair{&std::as_const(grounds), grass.value()},
              std::pair{&meshes.pavement, pavement.value()}, std::pair{&taxiways, pavement.value()},
              std::pair{&meshes.markings, paint.value()},
              std::pair{&std::as_const(painted_mesh), painted.value()}}) {
            const world::PlacedMesh placed =
                world::place_on_field(*mesh, airfield, mesh == &grounds ? kGrassLayerM : kPavementLayerM);
            const auto piece = landscape.add(placed.mesh, placed.centre_ecef_m, material);
            if (!piece) {
                return piece.error();
            }
            landscape.airports_.push_back(piece.value());
        }
        const world::PlacedMesh lights = world::light_mesh(airfield, world::airport_lights(airfield));
        const auto piece = landscape.add(lights.mesh, lights.centre_ecef_m, light.value());
        if (!piece) {
            return piece.error();
        }
        landscape.airports_.push_back(piece.value());
    }
    return landscape;
}

core::Result<Landscape::Piece> Landscape::add(const core::MeshData& mesh, const glm::dvec3& centre_ecef_m,
                                              rendering::MaterialId material) {
    const auto id = renderer_->add_ground_mesh(mesh, material);
    if (!id) {
        return id.error();
    }
    renderer_->set_ground_transform(id.value(), render_from_ecef_axes(render_frame_, centre_ecef_m));
    return Piece{centre_ecef_m, id.value(), std::nullopt};
}

core::Result<void> Landscape::update(const glm::dvec3& centre_ecef_m, Wait wait) {
    const simulation::GeodeticPosition centre = simulation::geodetic_from_ecef(centre_ecef_m);
    const world::TerrainChanges changes =
        wait == Wait::kForAllTiles ? streamer_.load_all(centre) : streamer_.update(centre);
    // Low shows what is near, balanced up to about 3.5 km away, high up to 7.
    const rendering::GraphicsQuality quality = renderer_->quality();
    const int coarsest_scenery = quality == rendering::GraphicsQuality::kLow ? world::kFinestTileLevel
                                 : quality == rendering::GraphicsQuality::kBalanced
                                     ? world::kFinestTileLevel - 1
                                     : world::kCoarsestSceneryLevel;
    for (const world::TileKey& key : changes.removed) {
        const Piece& piece = tiles_.at(key);
        renderer_->remove_ground_mesh(piece.mesh);
        if (piece.scenery) {
            renderer_->remove_ground_mesh(*piece.scenery);
        }
        tiles_.erase(key);
    }
    for (const world::LoadedTile& loaded : changes.added) {
        auto piece = add(loaded.tile.mesh, loaded.tile.centre_ecef_m, terrain_material_);
        if (!piece) {
            return piece.error();
        }
        if (loaded.key.level >= coarsest_scenery && !loaded.tile.scenery.indices.empty()) {
            const auto scenery = renderer_->add_ground_mesh(loaded.tile.scenery, scenery_material_,
                                                            quality == rendering::GraphicsQuality::kHigh &&
                                                                loaded.key.level == world::kFinestTileLevel);
            if (!scenery) {
                return scenery.error();
            }
            renderer_->set_ground_transform(scenery.value(),
                                            render_from_ecef_axes(render_frame_, loaded.tile.centre_ecef_m));
            piece.value().scenery = scenery.value();
        }
        tiles_.emplace(loaded.key, piece.value());
    }
    std::vector<world::TileKey> visible(streamer_.visible().begin(), streamer_.visible().end());
    std::ranges::sort(visible);
    for (const auto& [key, piece] : tiles_) {
        const bool shown = std::ranges::binary_search(visible, key);
        renderer_->set_ground_visible(piece.mesh, shown);
        if (piece.scenery) {
            renderer_->set_ground_visible(*piece.scenery, shown);
        }
    }
    return {};
}

void Landscape::place(const simulation::LocalFrame& render_frame) {
    render_frame_ = render_frame;
    for (const auto& [key, piece] : tiles_) {
        const glm::dmat4 placed = render_from_ecef_axes(render_frame_, piece.centre_ecef_m);
        renderer_->set_ground_transform(piece.mesh, placed);
        if (piece.scenery) {
            renderer_->set_ground_transform(*piece.scenery, placed);
        }
    }
    for (const Piece& piece : airports_) {
        renderer_->set_ground_transform(piece.mesh,
                                        render_from_ecef_axes(render_frame_, piece.centre_ecef_m));
    }
}

} // namespace circuit::game
