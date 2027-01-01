#include "game/landscape.h"

#include "game/render_anchor.h"
#include "world/airfield.h"
#include "world/airport_buildings.h"
#include "world/airport_layout.h"
#include "world/airport_lights.h"
#include "world/airport_signs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/trigonometric.hpp>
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
                     rendering::MaterialId terrain_material)
    : renderer_(&renderer), terrain_material_(terrain_material),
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

    Landscape landscape(renderer, terrain, ground.value());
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
    return Piece{centre_ecef_m, id.value()};
}

core::Result<void> Landscape::update(const glm::dvec3& centre_ecef_m, Wait wait) {
    const simulation::GeodeticPosition centre = simulation::geodetic_from_ecef(centre_ecef_m);
    const world::TerrainChanges changes =
        wait == Wait::kForAllTiles ? streamer_.load_all(centre) : streamer_.update(centre);
    for (const world::TileKey& key : changes.removed) {
        renderer_->remove_ground_mesh(tiles_.at(key).mesh);
        tiles_.erase(key);
    }
    for (const world::LoadedTile& loaded : changes.added) {
        const auto piece = add(loaded.tile.mesh, loaded.tile.centre_ecef_m, terrain_material_);
        if (!piece) {
            return piece.error();
        }
        tiles_.emplace(loaded.key, piece.value());
    }
    std::vector<world::TileKey> visible(streamer_.visible().begin(), streamer_.visible().end());
    std::ranges::sort(visible);
    for (const auto& [key, piece] : tiles_) {
        renderer_->set_ground_visible(piece.mesh, std::ranges::binary_search(visible, key));
    }
    return {};
}

void Landscape::place(const simulation::LocalFrame& render_frame) {
    render_frame_ = render_frame;
    for (const auto& [key, piece] : tiles_) {
        renderer_->set_ground_transform(piece.mesh,
                                        render_from_ecef_axes(render_frame_, piece.centre_ecef_m));
    }
    for (const Piece& piece : airports_) {
        renderer_->set_ground_transform(piece.mesh,
                                        render_from_ecef_axes(render_frame_, piece.centre_ecef_m));
    }
}

} // namespace circuit::game
