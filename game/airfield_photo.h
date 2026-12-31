#pragma once

#include "engine/core/image.h"
#include "world/airport_buildings.h"
#include "world/airport_layout.h"
#include "world/terrain_function.h"

#include <chrono>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <vector>

namespace circuit::game {

/// An airfield as from a reconnaissance aircraft, for the launch screen. It is painted on the processor from
/// the same terrain, layout and buildings as the world, so nothing has to be loaded. A picture takes a good
/// part of a second, so it is painted a few milliseconds at a time.
class AirfieldPhoto {
public:
    /// `world` must outlive it.
    explicit AirfieldPhoto(const world::TerrainFunction& world) : world_(&world) {}

    void request(const world::Airfield& airfield, glm::uvec2 size_px);
    /// Paints for about `budget`. True if the picture just became ready.
    bool work(std::chrono::microseconds budget);
    /// Null until the requested one is ready.
    std::shared_ptr<const core::Image> image() const { return finished_; }

    /// Where a place on the airfield, `up_m` above it, is in the picture.
    glm::vec2 px_from_field(const world::FieldPositionM& position, double up_m) const;

private:
    /// Pixels between two samples of the terrain.
    static constexpr int kCell = 4;

    glm::dvec3 ray(glm::dvec2 px) const;
    glm::vec3 terrain_color(const world::FieldPositionM& position) const;
    void sample_row();
    void paint_row(int y);
    glm::vec3 ground_color(const world::FieldPositionM& position, glm::vec3 terrain, double texture_m) const;
    void add_buildings();

    const world::TerrainFunction* world_;
    world::Airfield airfield_;
    world::AirportLayout layout_;
    std::vector<world::Building> buildings_;
    /// Of the field: x right, y along the runway, z up.
    glm::dvec3 eye_m_{0.0};
    glm::dvec3 forward_{0.0};
    glm::dvec3 right_{0.0};
    glm::dvec3 up_{0.0};
    double px_per_unit_ = 1.0;
    glm::dvec2 centre_px_{0.0}; ///< Where forward_ is.
    core::Image image_;
    int next_row_ = 0;
    std::vector<glm::vec3> terrain_; ///< One for each corner of a cell; none where there is sky.
    std::shared_ptr<const core::Image> finished_;
    bool busy_ = false;
};

} // namespace circuit::game
