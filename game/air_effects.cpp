#include "game/air_effects.h"

#include "aircraft/model_pose.h"
#include "simulation/aerodynamics.h"
#include "simulation/standard_atmosphere.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <numbers>
#include <variant>

namespace circuit::game {
namespace {

using simulation::AircraftState;

/// Mist with this much water is as thick as it gets in the picture. Estimated from photographs of jets over
/// the sea.
constexpr double kThickMist_kg_m3 = 0.0025;
constexpr double kGamma = 1.4;
constexpr double kPatternS = 512.0; ///< The moving patterns start again after this time.

double share_of_mist(const MoistAir& air, double pressure_drop) {
    return std::clamp(condensed_kg_m3(air, pressure_drop) / kThickMist_kg_m3, 0.0, 1.0);
}

/// 1 where the flow over the aircraft is partly faster than sound and ends in a shock.
double transonic(double mach) {
    return glm::smoothstep(0.93, 0.98, mach) * (1.0 - glm::smoothstep(1.05, 1.12, mach));
}

/// What is left of the cone this long after it formed. It lasts a moment, also if the speed stays there.
double cone_left(double since_s) {
    constexpr double kWholeS = 3.0;
    constexpr double kGoneS = 5.0;
    return 1.0 - glm::smoothstep(kWholeS, kGoneS, since_s);
}

/// Both sides of the aircraft, or the one in the middle.
std::vector<glm::dvec3> mirrored(const glm::dvec3& right_m) {
    if (right_m.x == 0.0) {
        return {right_m};
    }
    return {right_m, {-right_m.x, right_m.y, right_m.z}};
}

glm::dvec3 on_aircraft(const AircraftState& state, const glm::dvec3& body_m) {
    return state.position_ecef_m + state.ecef_from_body * body_m;
}

/// Where places on an aircraft are drawn.
struct Placed {
    glm::dvec3 position_m;
    glm::dquat render_from_body;

    Placed(const AircraftState& state, const simulation::LocalFrame& frame)
        : position_m(frame.position_to_local(state.position_ecef_m)),
          render_from_body(frame.local_from_ecef() * state.ecef_from_body) {}
    Placed(const glm::dvec3& position, const glm::dquat& turn)
        : position_m(position), render_from_body(turn) {}
    glm::vec3 at(const glm::dvec3& body_m) const { return glm::vec3(position_m + render_from_body * body_m); }
    glm::vec4 turn() const {
        const glm::quat q(render_from_body);
        return {q.x, q.y, q.z, q.w};
    }
};

/// A box in body axes. Every corner has its place in the aircraft in `a`, with `amount`.
void add_box(rendering::EffectMesh& mesh, const Placed& placed, const glm::dvec3& origin_m,
             const glm::dvec3& low_m, const glm::dvec3& high_m, double amount, const glm::vec4& c,
             const glm::vec4& d) {
    constexpr std::array<std::uint32_t, 36> kFaces{0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                                   2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    for (unsigned corner = 0; corner < 8; ++corner) {
        const glm::dvec3 local_m((corner & 1U) != 0 ? high_m.x : low_m.x,
                                 (corner & 2U) != 0 ? high_m.y : low_m.y,
                                 (corner & 4U) != 0 ? high_m.z : low_m.z);
        mesh.vertices.push_back({placed.at(origin_m + local_m),
                                 glm::vec4(glm::vec3(local_m), static_cast<float>(amount)), placed.turn(), c,
                                 d});
    }
    for (const std::uint32_t index : kFaces) {
        mesh.indices.push_back(first + index);
    }
}

/// Turned with the flaps of the nozzle, about the middle between their hinges. Places are then relative to
/// that `pivot_m`, which is in body axes. Both sides turn alike.
Placed along_nozzle(const Placed& placed, const aircraft::ModelDefinition& model,
                    const aircraft::ControlSurface& flap, const AircraftState& state,
                    const glm::dvec3& pivot_m) {
    const glm::dmat3 body_from_model(aircraft::body_from_model(model));
    const glm::dmat3 turn = body_from_model * glm::dmat3(aircraft::surface_rotation(flap, state)) *
                            glm::transpose(body_from_model);
    return {placed.position_m + placed.render_from_body * pivot_m,
            placed.render_from_body * glm::quat_cast(turn)};
}

/// For shaders/flame.mat.
void add_flame(rendering::EffectMesh& mesh, const Placed& placed, const glm::dvec3& exit_m,
               double half_width_m, double half_height_m, double flame, double glow, double time_s) {
    const double size_m = std::sqrt(half_width_m * half_height_m);
    const double length_m = size_m * std::lerp(3.0, 15.0, flame);
    const glm::dvec3 across(1.6 * half_width_m + 0.3 * size_m, 1.6 * half_height_m + 0.3 * size_m, 0.0);
    add_box(mesh, placed, exit_m, glm::dvec3(0.0, 0.0, -1.0 * size_m) - across,
            glm::dvec3(0.0, 0.0, flame > 0.0 ? length_m : 0.05) + across, flame,
            glm::vec4(half_width_m, half_height_m, length_m, glow),
            glm::vec4(std::fmod(time_s, kPatternS), exit_m.x, 0.0, 0.0));
}

/// For shaders/wing_mist.mat.
void add_wing_mist(rendering::EffectMesh& mesh, const Placed& placed, const aircraft::WingOutline& wing,
                   double amount, double time_s) {
    constexpr double kThickM = 0.9;
    for (const double side : {1.0, -1.0}) {
        const double root_x = side * wing.root_front_m.x;
        const double tip_x = side * wing.tip_front_m.x;
        const double low_y = std::max(wing.root_front_m.y, wing.tip_front_m.y);
        const double behind_m = 0.2 * (wing.root_back_m.z - wing.root_front_m.z);
        add_box(mesh, placed, glm::dvec3(0.0),
                {std::min(root_x, tip_x), low_y, std::min(wing.root_front_m.z, wing.tip_front_m.z)},
                {std::max(root_x, tip_x), low_y + kThickM,
                 std::max(wing.root_back_m.z, wing.tip_back_m.z) + behind_m},
                amount, glm::vec4(root_x, tip_x, wing.root_front_m.z, wing.tip_front_m.z),
                glm::vec4(wing.root_back_m.z, wing.tip_back_m.z, low_y, std::fmod(time_s, kPatternS)));
    }
}

/// Thin shells, one in another, for shaders/shock_cone.mat.
void add_shock_cone(rendering::EffectMesh& mesh, const Placed& placed, const aircraft::WingOutline& wing,
                    double amount, double time_s) {
    constexpr int kAround = 56;
    constexpr int kAlong = 10;
    constexpr int kShells = 12;
    const double chord_m = wing.root_back_m.z - wing.root_front_m.z;
    const double from_z = wing.root_front_m.z + 0.05 * chord_m;
    const double narrow_m = wing.root_front_m.x + 0.2;
    const double wide_m = 0.85 * wing.tip_front_m.x;
    const double to_z = wing.root_back_m.z - 0.10 * chord_m;
    const double middle_y = wing.root_front_m.y;
    for (int shell = 0; shell < kShells; ++shell) {
        const double inner = 1.0 - 0.033 * shell;
        const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
        for (int i = 0; i <= kAlong; ++i) {
            const double t = static_cast<double>(i) / kAlong;
            const double radius_m = inner * std::lerp(narrow_m, wide_m, std::pow(t, 0.75));
            const double slope =
                inner * (wide_m - narrow_m) * 0.75 * std::pow(std::max(t, 0.05), -0.25) / (to_z - from_z);
            for (int k = 0; k <= kAround; ++k) {
                const double angle = 2.0 * std::numbers::pi * k / kAround;
                const glm::dvec3 out(std::cos(angle), std::sin(angle), 0.0);
                const glm::dvec3 place =
                    glm::dvec3(0.0, middle_y, std::lerp(from_z, to_z, t)) + out * radius_m;
                const glm::dvec3 normal =
                    placed.render_from_body * glm::normalize(out - glm::dvec3(0.0, 0.0, slope));
                mesh.vertices.push_back({placed.at(place),
                                         {glm::vec3(place), static_cast<float>(amount)},
                                         {glm::vec3(normal), static_cast<float>(t)},
                                         {static_cast<float>(std::fmod(time_s, kPatternS)),
                                          static_cast<float>(shell), 0.0F, 0.0F}});
            }
        }
        for (std::uint32_t i = 0; i < kAlong; ++i) {
            for (std::uint32_t k = 0; k < kAround; ++k) {
                const std::uint32_t a = first + i * (kAround + 1) + k;
                const std::uint32_t b = a + kAround + 1;
                mesh.indices.insert(mesh.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
            }
        }
    }
}

} // namespace

AirShow air_show(const AircraftState& state, const simulation::AircraftConfiguration& configuration,
                 const MoistAir& air) {
    AirShow show;
    if (const auto* jet = std::get_if<simulation::JetParameters>(&configuration.engine)) {
        // The last tenth of the lever is the afterburner: engine_output() in simulation/propulsion.cpp.
        show.flame = jet->wet_thrust_n > 0.0 ? std::clamp((state.throttle - 0.9) / 0.1, 0.0, 1.0) : 0.0;
        show.glow = std::clamp(state.throttle / 0.9, 0.0, 1.0);
    }
    const double density_kg_m3 = air.pressure_pa / (287.05 * air.temperature_k);
    const double sound_m_s = std::sqrt(kGamma * 287.05 * air.temperature_k);
    const glm::dvec3 velocity = glm::inverse(state.ecef_from_body) * state.velocity_ecef_m_s;
    const double speed_m_s = glm::length(velocity);
    constexpr double kFlyingM_s = 40.0;
    if (speed_m_s < kFlyingM_s || state.on_ground) {
        return show;
    }
    show.contrail = state.throttle > 0.05 && leaves_contrail(air);

    const double alpha_rad = std::atan2(-velocity.y, -velocity.z);
    const double cl = simulation::lift_coefficient(configuration.aero,
                                                   simulation::lift_curve(configuration, state), alpha_rad);
    const double lift_pa = std::abs(cl) * 0.5 * density_kg_m3 * speed_m_s * speed_m_s;
    // The upper side carries more than half of the lift. Estimated.
    show.wing_mist = share_of_mist(air, 0.55 * lift_pa / air.pressure_pa);

    // Circulation of an elliptical wing. The core is 3 percent of the span wide where the mist is seen, and
    // at its heart the pressure is lower by 0.87 rho (circulation / 2 pi r)^2, for a vortex of Lamb and
    // Oseen.
    const double span_m = std::sqrt(configuration.aero.area_m2 * configuration.aero.aspect_ratio);
    const double circulation_m2_s =
        lift_pa * configuration.aero.area_m2 / (density_kg_m3 * speed_m_s * span_m * std::numbers::pi / 4.0);
    const double swirl_m_s = circulation_m2_s / (2.0 * std::numbers::pi * 0.03 * span_m);
    show.vortex = share_of_mist(air, 0.87 * density_kg_m3 * swirl_m_s * swirl_m_s / air.pressure_pa);

    // Around the thickest part the flow is faster by a third of the speed of sound, then a shock stops it.
    // Estimated.
    const double mach = speed_m_s / sound_m_s;
    const double local = mach + 0.35 * transonic(mach);
    const double cooled = (1.0 + 0.2 * mach * mach) / (1.0 + 0.2 * local * local);
    show.shock_cone = share_of_mist(air, 1.0 - std::pow(cooled, 3.5));
    return show;
}

void AirEffects::update(double elapsed_s, std::span<const Jet> jets,
                        const std::optional<glm::dvec3>& missile_ecef_m,
                        const rendering::CloudLayer& clouds) {
    now_s_ += elapsed_s;
    for (auto& [id, wake] : wakes_) {
        wake.seen = false;
    }
    for (const Jet& jet : jets) {
        const AircraftState& state = *jet.state;
        Wake& wake = wakes_[jet.id];
        wake.seen = true;
        const MoistAir air =
            moist_air(simulation::geodetic_from_ecef(state.position_ecef_m).height_m, clouds);
        const AirShow next = air_show(state, *jet.configuration, air);
        // Mist comes and goes in a tenth of a second, the flame of the afterburner a little slower.
        const auto follow = [&](double& value, double target, double time_s) {
            value += (target - value) * (1.0 - std::exp(-elapsed_s / time_s));
            value = std::abs(value - target) < 1e-3 ? target : value;
        };
        follow(wake.show.flame, next.flame, 0.20);
        follow(wake.show.glow, next.glow, 0.5);
        follow(wake.show.wing_mist, next.wing_mist, 0.10);
        wake.cone_s = next.shock_cone > 0.0 ? wake.cone_s + elapsed_s : 0.0;
        follow(wake.show.shock_cone, next.shock_cone * cone_left(wake.cone_s), 0.15);
        wake.show.vortex = next.vortex;
        wake.show.contrail = next.contrail;

        std::vector<glm::dvec3> cores;
        if (const auto& wing = jet.model->wing) {
            cores = mirrored(wing->tip_back_m);
            if (const auto& strake_m = wing->strake_m) {
                const auto strakes = mirrored(*strake_m);
                cores.insert(cores.end(), strakes.begin(), strakes.end());
            }
        }
        std::vector<glm::dvec3> exits;
        if (const auto& nozzle = jet.model->nozzle) {
            exits = mirrored(nozzle->exit_m);
        }
        wake.vortices.resize(cores.size(), Trail(kVortexLook));
        wake.contrails.resize(exits.size(), Trail(kContrailLook));
        for (std::size_t i = 0; i < cores.size(); ++i) {
            wake.vortices[i].extend(now_s_, on_aircraft(state, cores[i]), next.vortex);
        }
        for (std::size_t i = 0; i < exits.size(); ++i) {
            wake.contrails[i].extend(now_s_, on_aircraft(state, exits[i]), next.contrail ? 1.0 : 0.0);
        }
    }
    // What is gone leaves its trails behind for a while.
    std::erase_if(wakes_, [&](auto& entry) {
        Wake& wake = entry.second;
        if (wake.seen) {
            return false;
        }
        wake.show = {};
        bool left = false;
        for (auto* trails : {&wake.vortices, &wake.contrails}) {
            for (Trail& trail : *trails) {
                trail.age(now_s_);
                left = left || !trail.empty();
            }
        }
        return !left;
    });

    if (missile_ecef_m) {
        if (missile_ecef_m_ && glm::distance(*missile_ecef_m, *missile_ecef_m_) > 0.01) {
            missile_course_ecef_ = glm::normalize(*missile_ecef_m - *missile_ecef_m_);
        }
        smoke_.extend(now_s_, *missile_ecef_m, 1.0);
    } else {
        missile_course_ecef_ = glm::dvec3(0.0);
        smoke_.end();
        smoke_.age(now_s_);
    }
    missile_ecef_m_ = missile_ecef_m;
}

namespace {

/// It shines backwards from the middle of the brightest part, one metre behind the nozzle.
rendering::FlameLight flame_light(const Placed& jet, const glm::dvec3& exit_m, double flame, double now_s) {
    const double flicker = 1.0 + 0.04 * std::sin(67.0 * now_s) + 0.03 * std::sin(109.0 * now_s + exit_m.x);
    return {glm::dvec3(jet.at(exit_m + glm::dvec3(0.0, 0.0, 1.0))),
            glm::vec3(jet.render_from_body * glm::dvec3(0.0, 0.0, 1.0)), static_cast<float>(flame * flicker)};
}

} // namespace

AirEffects::Meshes AirEffects::meshes(std::span<const Jet> jets, const simulation::LocalFrame& frame) const {
    Meshes result;
    constexpr double kSeen = 0.01;
    for (const Jet& jet : jets) {
        const auto wake = wakes_.find(jet.id);
        if (wake == wakes_.end()) {
            continue;
        }
        const AirShow& show = wake->second.show;
        const Placed placed(*jet.state, frame);
        if (const auto& nozzle = jet.model->nozzle; nozzle && show.glow > kSeen) {
            const auto& flap = nozzle->steered_by;
            for (const glm::dvec3& exit_m : mirrored(nozzle->exit_m)) {
                glm::dvec3 pivot_m(0.0);
                Placed jet_axes = placed;
                if (flap) {
                    const glm::dvec3 hinge_m(aircraft::body_from_model(*jet.model) *
                                             glm::dvec4(flap->hinge_a, 1.0));
                    pivot_m = {exit_m.x, exit_m.y, hinge_m.z};
                    jet_axes = along_nozzle(placed, *jet.model, *flap, *jet.state, pivot_m);
                }
                add_flame(result.flames, jet_axes, exit_m - pivot_m, nozzle->half_width_m,
                          nozzle->half_height_m, show.flame, show.glow, now_s_);
                if (show.flame > kSeen) {
                    result.lights.push_back(flame_light(jet_axes, exit_m - pivot_m, show.flame, now_s_));
                }
            }
        }
        if (const auto& wing = jet.model->wing; wing && show.wing_mist > kSeen) {
            add_wing_mist(result.wing_mist, placed, *wing, show.wing_mist, now_s_);
        }
        if (const auto& wing = jet.model->wing; wing && show.shock_cone > kSeen) {
            add_shock_cone(result.shock_cones, placed, *wing, show.shock_cone, now_s_);
        }
    }
    for (const auto& [id, wake] : wakes_) {
        for (const Trail& trail : wake.vortices) {
            trail.draw(now_s_, frame, result.trails);
        }
        for (const Trail& trail : wake.contrails) {
            trail.draw(now_s_, frame, result.contrails);
        }
    }
    smoke_.draw(now_s_, frame, result.trails);
    if (missile_ecef_m_ && missile_course_ecef_ != glm::dvec3(0.0)) {
        const glm::dvec3 course = frame.vector_to_local(missile_course_ecef_);
        const glm::dvec3 up =
            std::abs(course.y) < 0.99 ? glm::dvec3(0.0, 1.0, 0.0) : glm::dvec3(1.0, 0.0, 0.0);
        add_flame(result.flames, {frame.position_to_local(*missile_ecef_m_), glm::quatLookAt(course, up)},
                  {0.0, 0.0, 1.8}, 0.09, 0.09, 1.0, 1.0, now_s_);
    }
    std::ranges::stable_sort(result.lights, std::ranges::greater{}, &rendering::FlameLight::strength);
    return result;
}

void AirEffects::clear() {
    wakes_.clear();
    smoke_.clear();
    missile_ecef_m_.reset();
}

AirShow AirEffects::show(int id) const {
    const auto wake = wakes_.find(id);
    return wake == wakes_.end() ? AirShow{} : wake->second.show;
}

} // namespace circuit::game
