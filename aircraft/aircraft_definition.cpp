#include "aircraft/aircraft_definition.h"

#include "engine/core/file.h"
#include "engine/core/key_value_file.h"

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

    std::string text(const std::string& key) { return take(key, file_.text(key), std::string()); }
    bool boolean(const std::string& key) { return take(key, file_.boolean(key), false); }

    double number(const std::string& key, double low, double high) {
        const double value = take(key, file_.number(key), low);
        if (!(value >= low && value <= high)) {
            fail(std::format("'{}' is {}, outside {} to {}", key, value, low, high));
        }
        return value;
    }

    glm::dvec3 vector(const std::string& key) {
        const auto values = take(key, file_.numbers(key, 3), std::vector<double>{0.0, 0.0, 0.0});
        return {values[0], values[1], values[2]};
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

core::Result<AircraftDefinition> read_definition(const core::KeyValueFile& file, const std::string& name) {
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
        if (glm::distance(surface.hinge_a, surface.hinge_b) < 1e-3) {
            read.fail(std::format("surface '{}' needs two distinct hinge points", node));
        }
        model.surfaces.push_back(std::move(surface));
    }

    if (auto error = read.finish()) {
        return core::Error{std::format("Aircraft definition {}: {}", name, error->message)};
    }
    return definition;
}

} // namespace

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
    return read_definition(file.value(), name);
}

} // namespace circuit::aircraft
