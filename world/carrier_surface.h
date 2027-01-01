#pragma once

#include "world/carrier.h"
#include "world/terrain_surface.h"

#include <optional>

namespace circuit::world {

/// The ground, and the ship's deck on top of the water. Move the ship between steps only.
class CarrierSurface final : public simulation::SurfaceQuery {
public:
    CarrierSurface(const TerrainSurface& ground, const CarrierPose& carrier)
        : ground_(ground), carrier_(carrier) {}

    void move_to(const CarrierPose& carrier) { carrier_ = carrier; }
    const CarrierPose& carrier() const { return carrier_; }

    simulation::SurfaceSample sample(const simulation::GeodeticPosition& position) const override;
    std::optional<simulation::ArrestingCable>
    arresting_cable(const simulation::GeodeticPosition& position) const override;
    std::optional<simulation::Catapult> catapult(const simulation::GeodeticPosition& position) const override;

private:
    TerrainSurface ground_;
    CarrierPose carrier_;
};

} // namespace circuit::world
