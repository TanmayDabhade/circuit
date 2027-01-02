#pragma once

#include "aircraft/aircraft_definition.h"
#include "engine/rendering/clouds.h"
#include "engine/rendering/effect_mesh.h"
#include "engine/rendering/night_lights.h"
#include "game/air_trail.h"
#include "game/moist_air.h"
#include "simulation/aircraft_state.h"
#include "simulation/geodesy.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace circuit::game {

/// What can be seen of the air around a jet, each from 0, nothing, to 1.
struct AirShow {
    double flame = 0.0;      ///< Of the afterburner.
    double glow = 0.0;       ///< Inside the nozzle.
    double vortex = 0.0;     ///< Mist in the cores of the vortices from the wing tips.
    double wing_mist = 0.0;  ///< Over the wings.
    double shock_cone = 0.0; ///< Mist behind the nose close to the speed of sound.
    bool contrail = false;
};

/// A throttle above 0 stands for a running engine.
AirShow air_show(const simulation::AircraftState& state,
                 const simulation::AircraftConfiguration& configuration, const MoistAir& air);

/// Flames, mist and trails of all aircraft, and the smoke behind a missile. Only looks: nothing here acts on
/// the flight.
class AirEffects {
public:
    struct Jet {
        int id = 0; ///< The same from frame to frame.
        const simulation::AircraftState* state = nullptr;
        const simulation::AircraftConfiguration* configuration = nullptr;
        const aircraft::ModelDefinition* model = nullptr;
    };
    struct Meshes {
        rendering::EffectMesh trails;
        rendering::EffectMesh contrails;
        rendering::EffectMesh flames;
        rendering::EffectMesh wing_mist;
        rendering::EffectMesh shock_cones;
        std::vector<rendering::FlameLight> lights; ///< Of the flames, the strongest first.
    };

    /// Once per frame, with the time since the last one, 0 while the game is paused. `missile_ecef_m` is
    /// where one flies, if any.
    void update(double elapsed_s, std::span<const Jet> jets, const std::optional<glm::dvec3>& missile_ecef_m,
                const rendering::CloudLayer& clouds);
    /// Everything that can be seen now.
    Meshes meshes(std::span<const Jet> jets, const simulation::LocalFrame& frame) const;
    /// Air without a trace, as after a new start.
    void clear();
    /// What the last update() found for a jet.
    AirShow show(int id) const;

private:
    struct Wake {
        AirShow show;
        std::vector<Trail> vortices;
        std::vector<Trail> contrails;
        double cone_s = 0.0; ///< Since the cone of mist formed.
        bool seen = true;    ///< In the last update().
    };
    double now_s_ = 0.0;
    std::map<int, Wake> wakes_;
    Trail smoke_{kSmokeLook};
    std::optional<glm::dvec3> missile_ecef_m_;
    glm::dvec3 missile_course_ecef_{0.0};
};

} // namespace circuit::game
