#include "game/other_aircraft.h"

#include "aircraft/model_pose.h"
#include "game/detail_level.h"

#include <algorithm>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <utility>

namespace circuit::game {

core::Result<OtherAircraft::Model> OtherAircraft::load(const std::string& aircraft) const {
    const auto file = resources_->path("assets/aircraft/" + aircraft + "/aircraft.cfg");
    auto definition = aircraft::load_aircraft_definition(file);
    if (!definition) {
        return definition.error();
    }
    // The middle one of three: nobody looks into its cockpit, and there may be many.
    const auto files = detail_files(file.parent_path() / definition.value().model.file);
    const auto id = renderer_->load_model(files[files.size() / 2]);
    if (!id) {
        return id.error();
    }
    Model model{aircraft,
                std::nullopt,
                id.value(),
                std::move(definition.value().model),
                std::move(definition.value().configuration),
                {},
                {},
                {}};
    const auto find = [&](const auto& parts, std::vector<rendering::NodeId>& nodes) -> core::Result<void> {
        nodes.reserve(parts.size());
        for (const auto& part : parts) {
            const auto node = renderer_->find_node(model.id, part.node);
            if (!node) {
                return node.error();
            }
            nodes.push_back(node.value());
        }
        return {};
    };
    for (const auto& found :
         {find(model.description.surfaces, model.surfaces), find(model.description.gear, model.gear),
          find(model.description.bays, model.bays)}) {
        if (!found) {
            return found.error();
        }
    }
    return model;
}

core::Result<void> OtherAircraft::update(std::span<const OtherPilot> pilots,
                                         const simulation::LocalFrame& frame) {
    for (Model& model : models_) {
        const auto flown = std::ranges::find_if(pilots, [&](const OtherPilot& each) {
            return model.pilot == each.id && model.aircraft == each.aircraft;
        });
        if (model.pilot && flown == pilots.end()) {
            model.pilot.reset();
            renderer_->set_model_visible(model.id, false);
        }
    }
    bool loaded = false;
    for (const OtherPilot& pilot : pilots) {
        auto model = std::ranges::find_if(models_, [&](const Model& each) { return each.pilot == pilot.id; });
        if (model == models_.end()) {
            model = std::ranges::find_if(
                models_, [&](const Model& each) { return !each.pilot && each.aircraft == pilot.aircraft; });
            if (model == models_.end()) {
                if (loaded) {
                    continue; // In the next frame.
                }
                loaded = true;
                auto added = load(pilot.aircraft);
                if (!added) {
                    return added.error();
                }
                models_.push_back(std::move(added).value());
                model = std::prev(models_.end());
            }
            model->pilot = pilot.id;
            renderer_->set_model_visible(model->id, true);
        }
        pose(*model, pilot, frame);
    }
    return {};
}

void OtherAircraft::add_jets(std::span<const OtherPilot> pilots, std::vector<AirEffects::Jet>& jets) const {
    for (const OtherPilot& pilot : pilots) {
        const auto model = std::ranges::find_if(
            models_, [&](const Model& each) { return each.pilot == pilot.id && !pilot.crashed; });
        if (model != models_.end()) {
            jets.push_back({1 + pilot.id, &pilot.state, &model->configuration, &model->description});
        }
    }
}

void OtherAircraft::pose(const Model& model, const OtherPilot& pilot,
                         const simulation::LocalFrame& frame) const {
    const simulation::AircraftState& state = pilot.state;
    const glm::dmat4 render_from_body =
        glm::translate(glm::dmat4(1.0), frame.position_to_local(state.position_ecef_m)) *
        glm::mat4_cast(frame.local_from_ecef() * state.ecef_from_body);
    renderer_->set_model_transform(model.id, render_from_body * aircraft::body_from_model(model.description));
    for (std::size_t i = 0; i < model.surfaces.size(); ++i) {
        renderer_->set_node_motion(model.surfaces[i],
                                   aircraft::surface_rotation(model.description.surfaces[i], state));
    }
    for (std::size_t i = 0; i < model.gear.size(); ++i) {
        renderer_->set_node_motion(model.gear[i], aircraft::gear_rotation(model.description.gear[i], state));
    }
    for (std::size_t i = 0; i < model.bays.size(); ++i) {
        renderer_->set_node_motion(model.bays[i],
                                   aircraft::bay_rotation(model.description.bays[i], pilot.bay_opening));
    }
}

} // namespace circuit::game
