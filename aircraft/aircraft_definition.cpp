#include "aircraft/aircraft_definition.h"

#include "engine/core/file.h"
#include "engine/core/key_value_file.h"
#include "simulation/environment_state.h"

#include <cmath>
#include <format>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <optional>
#include <set>
#include <sstream>
#include <utility>

namespace circuit::aircraft {
namespace {

/// Reads fields one after another and remembers the first problem, so the caller checks once at the end.
class FieldReader {
public:
    explicit FieldReader(const core::KeyValueFile& file) : file_(file) {}
    bool contains(std::string_view key) const { return file_.contains(key); }

    std::string text(const std::string& key) { return take(key, file_.text(key), std::string()); }
    bool boolean(const std::string& key) { return take(key, file_.boolean(key), false); }

    double number(const std::string& key, double low, double high) {
        const double value = take(key, file_.number(key), low);
        if (!(value >= low && value <= high)) {
            fail(std::format("'{}' is {}, outside {} to {}", key, value, low, high));
        }
        return value;
    }

    int index(const std::string& key, int low, int high) {
        const double value = number(key, low, high);
        if (value < low || value > high) {
            return low;
        }
        const int result = static_cast<int>(value);
        if (value != result) {
            fail(key + " must be an integer");
        }
        return result;
    }

    glm::dvec3 vector(const std::string& key) {
        const auto values = take(key, file_.numbers(key, 3), std::vector<double>{0.0, 0.0, 0.0});
        return {values[0], values[1], values[2]};
    }

    /// x y z w, of unit length to the precision of a file with six decimals.
    glm::dquat rotation(const std::string& key) {
        const auto values = take(key, file_.numbers(key, 4), std::vector<double>{0.0, 0.0, 0.0, 1.0});
        const glm::dquat turn(values[3], values[0], values[1], values[2]);
        if (!(std::abs(glm::length(turn) - 1.0) < 1e-5)) {
            fail(std::format("'{}' is not a rotation: its length is {}, not 1", key, glm::length(turn)));
            return {1.0, 0.0, 0.0, 0.0};
        }
        return glm::normalize(turn);
    }

    void fail(std::string message) {
        if (!error_) {
            error_ = core::Error{std::move(message)};
        }
    }

    /// The first problem; failing that, any key nothing asked for, which is most likely a typo.
    std::optional<core::Error> finish() {
        for (const auto& [key, value] : file_.values()) {
            if (!used_.contains(key)) {
                fail(std::format("unknown key '{}'", key));
            }
        }
        return error_;
    }

private:
    template <typename T> T take(const std::string& key, core::Result<T> result, T fallback) {
        used_.insert(key);
        if (!result) {
            fail(result.error().message);
            return fallback;
        }
        return std::move(result).value();
    }

    const core::KeyValueFile& file_;
    std::set<std::string> used_;
    std::optional<core::Error> error_;
};

simulation::GroundRig read_ground_rig(FieldReader& read, const simulation::AircraftConfiguration& c) {
    simulation::GroundRig rig{};
    rig.centre_from_origin_body_m = {0, 0, read.number("wheels.centre_z_m", -20, 20)};
    rig.inertia_kg_m2 = {read.number("wheels.pitch_kg_m2", 1, 1e9), read.number("wheels.yaw_kg_m2", 1, 1e9),
                         read.number("wheels.roll_kg_m2", 1, 1e9)};
    const double nose = read.number("wheels.nose_forward_m", 0.01, 50);
    const double main = read.number("wheels.main_aft_m", 0.01, 50);
    const double half_track = read.number("wheels.track_m", 0.01, 50) / 2;
    const double nose_k = read.number("wheels.nose_spring_n_m", 1, 1e9);
    const double main_k = read.number("wheels.main_spring_n_m", 1, 1e9);
    const double nose_d = read.number("wheels.nose_damping_n_s_m", 0, 1e9);
    const double main_d = read.number("wheels.main_damping_n_s_m", 0, 1e9);
    // The existing origin height describes the loaded parked pose. Add static spring sag to get free length.
    const double weight =
        (c.empty_mass_kg + c.payload_mass_kg + c.fuel_capacity_kg) * simulation::kStandardGravityM_s2;
    const double nose_load = weight * main / (nose + main);
    const double main_height = c.origin_height_m + (weight - nose_load) / (2 * main_k);
    rig.struts[0] = {{0, -c.origin_height_m - nose_load / nose_k, -nose}, 0, nose_k, nose_d};
    rig.struts[1] = {{-half_track, -main_height, main}, 0, main_k, main_d};
    rig.struts[2] = {{half_track, -main_height, main}, 0, main_k, main_d};
    const double main_grip = read.number("wheels.main_grip", 0, 2);
    rig.grip = {read.number("wheels.nose_grip", 0, 2), main_grip, main_grip};
    rig.rolling_coefficient = c.gear.mu_paved;
    rig.cornering_per_rad = read.number("wheels.cornering_per_rad", 0, 100);
    rig.steer_limit_rad = glm::radians(read.number("wheels.steer_deg", 0, 89));
    if (read.contains("wheels.steer_until_m_s")) {
        rig.steer_until_m_s = read.number("wheels.steer_until_m_s", 1, 200);
    }
    rig.free_caster = read.boolean("wheels.free_caster");
    if (rig.free_caster && rig.steer_limit_rad > 0)
        read.fail("wheels.steer_deg must be zero with wheels.free_caster");
    return rig;
}

void read_physics(FieldReader& read, simulation::AircraftConfiguration& configuration) {
    configuration.aero.area_m2 = read.number("aero.area_m2", 0.001, 10000);
    configuration.aero.aspect_ratio = read.number("aero.aspect_ratio", 0.01, 100);
    configuration.aero.oswald = read.number("aero.oswald", 0.01, 1);
    configuration.aero.cl_zero = read.number("aero.cl_zero", -5, 5);
    configuration.aero.cl_alpha_per_rad = read.number("aero.cl_alpha_per_rad", 0.01, 20);
    configuration.aero.cl_max = read.number("aero.cl_max", 0.01, 10);
    configuration.aero.post_stall_per_rad = read.number("aero.post_stall_per_rad", 0, 20);
    configuration.aero.cd_zero = read.number("aero.cd_zero", 0, 5);
    configuration.aero.cd_gear = read.number("aero.cd_gear", 0, 5);
    configuration.aero.cd_hook = read.number("aero.cd_hook", 0, 5);
    configuration.aero.wave_peak = read.number("aero.wave_peak", 0, 5);
    configuration.aero.wave_tail = read.number("aero.wave_tail", 0, 5);
    configuration.aero.side_force = read.number("aero.side_force", 0, 10);
    configuration.flaps.automatic = read.boolean("flaps.automatic");
    configuration.flaps.gear_angle_rad = glm::radians(read.number("flaps.gear_angle_deg", 0, 90));
    configuration.flaps.cl_per_rad = read.number("flaps.cl_per_deg", 0, 1) / glm::radians(1.0);
    configuration.flaps.cl_max_per_rad = read.number("flaps.cl_max_per_deg", 0, 1) / glm::radians(1.0);
    configuration.flaps.cd_per_rad = read.number("flaps.cd_per_deg", 0, 1) / glm::radians(1.0);
    auto& flaps = configuration.flaps;
    const int count = read.index("flaps.count", 1, 32);
    flaps.takeoff_setting = read.index("flaps.takeoff_setting", 0, count - 1);
    for (int i = 0; i < count; ++i) {
        const auto prefix = std::format("flaps.{}.", i);
        const double angle = glm::radians(read.number(prefix + "angle_deg", 0, i == 0 ? 0 : 90));
        const double limit = read.number(prefix + "limit_m_s", i == 0 ? 0 : 0.01, i == 0 ? 0 : 2000);
        if (i > 0 && angle <= flaps.settings.back().angle_rad) {
            read.fail(prefix + "angle_deg must increase with setting");
        }
        flaps.settings.push_back({angle, limit});
    }
    configuration.gear.limit_m_s = read.number("gear.limit_m_s", 0, 2000);
    configuration.gear.mu_paved = read.number("gear.mu_paved", 0, 2);
    configuration.gear.mu_rough = read.number("gear.mu_rough", 0, 2);
    configuration.gear.scrub_per_s = read.number("gear.scrub_per_s", 0, 10);
    configuration.gear.braking_m_s2 = read.number("gear.braking_m_s2", 0, 100);
    configuration.gear.steering_rad_s = read.number("gear.steering_rad_s", 0, 10);
    configuration.gear.max_pitch_rad = glm::radians(read.number("gear.max_pitch_deg", 0, 90));
    configuration.response.pitch_rad_s = read.number("response.pitch_rad_s", 0.001, 20);
    configuration.response.roll_rad_s = read.number("response.roll_rad_s", 0.001, 20);
    configuration.response.yaw_rad_s = read.number("response.yaw_rad_s", 0.001, 20);
    configuration.response.reference_m_s = read.number("response.reference_m_s", 0.01, 2000);
    configuration.response.min_g = read.number("response.min_g", -100, 0);
    configuration.response.max_g = read.number("response.max_g", 1, 100);
    configuration.response.alpha_limit_rad = glm::radians(read.number("response.alpha_limit_deg", 0, 90));
    configuration.response.vne_m_s = read.number("response.vne_m_s", 0.01, 2000);
    configuration.response.approach_m_s = read.number("response.approach_m_s", 0.01, 2000);
    if (read.contains("speed_brake.cd")) {
        simulation::SpeedBrakeParameters brake;
        brake.cd = read.number("speed_brake.cd", 0, 1);
        brake.travel_time_s = read.number("speed_brake.travel_time_s", 0, 60);
        brake.gear_down_share = read.number("speed_brake.gear_down_share", 0, 1);
        configuration.speed_brake = brake;
    }
    if (read.contains("hook.tip_m")) {
        simulation::HookParameters hook;
        hook.tip_body_m = read.vector("hook.tip_m");
        hook.travel_time_s = read.number("hook.travel_time_s", 0, 60);
        configuration.hook = hook;
    }
    if (read.contains("launch_bar")) {
        configuration.launch_bar = read.boolean("launch_bar");
    }
    const auto kind = read.text("engine.kind");
    if (kind == "jet") {
        simulation::JetParameters engine;
        engine.dry_thrust_n = read.number("jet.dry_thrust_n", 1, 1e7);
        engine.wet_thrust_n = read.number("jet.wet_thrust_n", 0, 1e7);
        engine.dry_tsfc_kg_per_n_s = read.number("jet.dry_tsfc_kg_per_n_h", 0.0001, 10) / 3600.0;
        engine.wet_tsfc_kg_per_n_s = read.number("jet.wet_tsfc_kg_per_n_h", 0, 10) / 3600.0;
        if (engine.wet_thrust_n != 0.0 && engine.wet_thrust_n <= engine.dry_thrust_n) {
            read.fail("jet.wet_thrust_n must exceed jet.dry_thrust_n or be zero");
        }
        if ((engine.wet_thrust_n == 0.0) != (engine.wet_tsfc_kg_per_n_s == 0.0)) {
            read.fail("jet.wet_thrust_n and jet.wet_tsfc_kg_per_n_h must both be zero for a dry jet");
        }
        configuration.engine = engine;
        if (read.contains("vectoring.angle_deg")) {
            simulation::VectoringParameters vectoring;
            vectoring.angle_rad = glm::radians(read.number("vectoring.angle_deg", 0.1, 45));
            vectoring.arm_m = read.number("vectoring.arm_m", 0.1, 50);
            vectoring.alpha_limit_rad = glm::radians(read.number("vectoring.alpha_limit_deg", 1, 75));
            configuration.vectoring = vectoring;
        }
    } else if (kind == "piston") {
        simulation::PistonParameters engine;
        engine.power_w = read.number("piston.power_w", 1, 1e8);
        engine.static_thrust_n = read.number("piston.static_thrust_n", 1, 1e7);
        engine.efficiency = read.number("piston.efficiency", 0.001, 1);
        engine.bsfc_kg_per_j = read.number("piston.bsfc_kg_per_kwh", 0.001, 10) / 3600000.0;
        engine.stability_per_s = read.number("piston.stability_per_s", 0, 100);
        engine.trim_m_s = read.number("piston.trim_m_s", 0.01, 2000);
        if (read.contains("piston.propeller_diameter_m") || read.contains("piston.reference_rpm") ||
            read.contains("piston.climb_efficiency")) {
            engine.propeller_diameter_m = read.number("piston.propeller_diameter_m", 0.1, 10);
            engine.reference_rpm = read.number("piston.reference_rpm", 100, 10000);
            engine.climb_efficiency = read.number("piston.climb_efficiency", 0.001, 1);
        }
        configuration.engine = engine;
    } else {
        read.fail("engine.kind must be jet or piston");
    }
}

core::Result<AircraftDefinition> read_definition(const core::KeyValueFile& file, const std::string& name,
                                                 bool require_model) {
    FieldReader read(file);
    AircraftDefinition definition;

    simulation::AircraftConfiguration& configuration = definition.configuration;
    configuration.id = read.text("id");
    configuration.name = read.text("name");
    configuration.empty_mass_kg = read.number("mass.empty_kg", 1.0, 1e6);
    configuration.payload_mass_kg = read.number("mass.payload_kg", 0.0, 1e6);
    configuration.fuel_capacity_kg = read.number("mass.fuel_capacity_kg", 0.0, 1e6);
    configuration.origin_height_m = read.number("gear.origin_height_m", 0.0, 20.0);
    configuration.retractable_gear = read.boolean("gear.retractable");
    configuration.gear_travel_time_s = read.number("gear.travel_time_s", 0.0, 60.0);
    configuration.surface_travel_time_s = read.number("controls.surface_travel_time_s", 0.0, 10.0);

    read_physics(read, configuration);
    configuration.ground_rig = read_ground_rig(read, configuration);

    if (require_model || file.contains("model.file")) {
        ModelDefinition& model = definition.model;
        model.file = read.text("model.file");
        model.nose_azimuth_deg = read.number("model.nose_azimuth_deg", -360.0, 360.0);
        model.origin_m = read.vector("model.origin_m");
        std::istringstream nodes(read.text("model.surfaces"));
        for (std::string node; nodes >> node;) {
            const std::string prefix = "surface." + node + ".";
            ControlSurface surface;
            surface.node = node;
            surface.hinge_a = read.vector(prefix + "hinge_a_m");
            surface.hinge_b = read.vector(prefix + "hinge_b_m");
            surface.elevator_rad = glm::radians(read.number(prefix + "elevator_deg", -90.0, 90.0));
            surface.aileron_rad = glm::radians(read.number(prefix + "aileron_deg", -90.0, 90.0));
            surface.rudder_rad = glm::radians(read.number(prefix + "rudder_deg", -90.0, 90.0));
            surface.trailing_flap = read.number(prefix + "trailing_flap", -1.0, 1.0);
            surface.leading_flap = read.number(prefix + "leading_flap", -1.0, 1.0);
            if (read.contains(prefix + "speed_brake_deg")) {
                surface.speed_brake_rad = glm::radians(read.number(prefix + "speed_brake_deg", -90.0, 90.0));
            }
            if (read.contains(prefix + "hook_deg")) {
                surface.hook_rad = glm::radians(read.number(prefix + "hook_deg", -120.0, 120.0));
            }
            if (glm::distance(surface.hinge_a, surface.hinge_b) < 1e-3) {
                read.fail(std::format("surface '{}' needs two distinct hinge points", node));
            }
            model.surfaces.push_back(std::move(surface));
        }
        std::istringstream gear_nodes(read.text("model.gear_parts"));
        for (std::string node; gear_nodes >> node;) {
            const std::string prefix = "gear." + node + ".";
            GearPart part;
            part.node = node;
            part.pivot = read.vector(prefix + "pivot_m");
            part.stowed = read.rotation(prefix + "stowed_xyzw");
            part.moves_from = read.number(prefix + "moves_from", 0.0, 1.0);
            part.moves_to = read.number(prefix + "moves_to", 0.0, 1.0);
            if (part.moves_to <= part.moves_from) {
                read.fail(std::format("gear part '{}' needs moves_from below moves_to", node));
            }
            if (read.contains(prefix + "steer_axis")) {
                const glm::dvec3 axis = read.vector(prefix + "steer_axis");
                if (axis.y <= 0.0) {
                    read.fail(std::format("the steering axis of gear part '{}' must point up", node));
                }
                part.steer_axis = axis;
            }
            model.gear.push_back(std::move(part));
        }
        if (read.contains("model.bay_parts")) {
            std::istringstream bay_nodes(read.text("model.bay_parts"));
            for (std::string node; bay_nodes >> node;) {
                const std::string prefix = "bay." + node + ".";
                BayPart part;
                part.node = node;
                part.pivot = read.vector(prefix + "pivot_m");
                part.open = read.rotation(prefix + "open_xyzw");
                model.bays.push_back(std::move(part));
            }
        }
        if (read.contains("canopy.node")) {
            model.canopy = BayPart{read.text("canopy.node"), read.vector("canopy.pivot_m"),
                                   read.rotation("canopy.open_xyzw")};
        }
        if (read.contains("nozzle.exit_m")) {
            Nozzle nozzle;
            nozzle.exit_m = read.vector("nozzle.exit_m");
            nozzle.half_width_m = read.number("nozzle.half_width_m", 0.01, 5.0);
            nozzle.half_height_m = read.number("nozzle.half_height_m", 0.01, 5.0);
            if (read.contains("nozzle.surface")) {
                const std::string flap = read.text("nozzle.surface");
                const auto steered_by = std::ranges::find(model.surfaces, flap, &ControlSurface::node);
                if (steered_by == model.surfaces.end()) {
                    read.fail(std::format("nozzle.surface '{}' is not in model.surfaces", flap));
                } else {
                    nozzle.steered_by = *steered_by;
                }
            }
            model.nozzle = nozzle;
        }
        if (read.contains("wing.root_front_m")) {
            WingOutline wing;
            wing.root_front_m = read.vector("wing.root_front_m");
            wing.root_back_m = read.vector("wing.root_back_m");
            wing.tip_front_m = read.vector("wing.tip_front_m");
            wing.tip_back_m = read.vector("wing.tip_back_m");
            if (read.contains("wing.strake_m")) {
                wing.strake_m = read.vector("wing.strake_m");
            }
            if (wing.tip_front_m.x <= wing.root_front_m.x || wing.root_back_m.z <= wing.root_front_m.z ||
                wing.tip_back_m.z <= wing.tip_front_m.z) {
                read.fail("the outline of the right wing must go outwards and backwards");
            }
            model.wing = wing;
        }
    }
    if (auto error = read.finish()) {
        return core::Error{std::format("Aircraft definition {}: {}", name, error->message)};
    }
    return definition;
}

} // namespace

core::Result<simulation::AircraftConfiguration>
load_aircraft_configuration(const std::filesystem::path& path) {
    auto file = core::KeyValueFile::load(path);
    if (!file)
        return file.error();
    auto definition = read_definition(file.value(), core::to_utf8(path), false);
    if (!definition)
        return definition.error();
    return std::move(definition.value().configuration);
}

core::Result<AircraftDefinition> load_aircraft_definition(const std::filesystem::path& path) {
    auto bytes = core::read_file(path);
    if (!bytes) {
        return bytes.error();
    }
    const std::string text(bytes.value().begin(), bytes.value().end());
    return parse_aircraft_definition(text, core::to_utf8(path));
}

core::Result<AircraftDefinition> parse_aircraft_definition(std::string_view text, const std::string& name) {
    const auto file = core::KeyValueFile::parse(text, name);
    if (!file) {
        return file.error();
    }
    return read_definition(file.value(), name, true);
}

} // namespace circuit::aircraft
