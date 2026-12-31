#include "game/flight_plan.h"

#include "aircraft/aircraft_definition.h"

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

namespace circuit::game {
namespace {

struct KnownAircraft {
    std::string_view id;
    bool has_model;
};
/// A list, not a search of the folder: a damaged file must be an error, not a missing aircraft or model.
constexpr std::array<KnownAircraft, 7> kAircraft{{
    {"f16c", true},
    {"f22a", true},
    {"f18c", true},
    {"f35a", true},
    {"f15e", true},
    {"c172s", false},
    {"da40ng", false},
}};

} // namespace

core::Result<FlightPlan> flight_plan(const CommandLine& options, std::span<const world::Airfield> airports) {
    const auto airport = std::ranges::find(airports, options.airport, &world::Airfield::ident);
    if (airport == airports.end()) {
        std::string known;
        for (const world::Airfield& each : airports) {
            known += std::format("\n  {}  {}", each.ident, each.name);
        }
        return core::Error{std::format("There is no airport '{}'. These exist:{}", options.airport, known)};
    }
    const auto aircraft = std::ranges::find(kAircraft, options.aircraft, &KnownAircraft::id);
    if (aircraft == kAircraft.end() || !aircraft->has_model) {
        std::string known;
        for (const KnownAircraft& each : kAircraft) {
            known += each.has_model ? std::format(" {}", each.id) : "";
        }
        return core::Error{
            std::format("The aircraft '{}' cannot be flown. These can:{}", options.aircraft, known)};
    }
    FlightPlan plan;
    plan.aircraft_id = options.aircraft;
    plan.airport = *airport;
    plan.start = options.start;
    plan.loadout = options.loadout;
    plan.local_time = options.local_time;
    return plan;
}

core::Result<std::vector<AircraftChoice>> load_aircraft_choices(const std::filesystem::path& folder) {
    std::vector<AircraftChoice> choices;
    for (const KnownAircraft& known : kAircraft) {
        const auto configuration = aircraft::load_aircraft_configuration(folder / known.id / "aircraft.cfg");
        if (!configuration) {
            return configuration.error();
        }
        choices.push_back(
            {std::string(known.id), configuration.value().name, configuration.value(), known.has_model});
    }
    return choices;
}

} // namespace circuit::game
