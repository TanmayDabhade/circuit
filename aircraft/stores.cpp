#include "aircraft/stores.h"

#include "simulation/environment_state.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/trigonometric.hpp>
#include <numbers>

namespace circuit::aircraft {
namespace {

constexpr double kKgPerLb = 0.45359237;
constexpr double kKgPerGallon = 6.7 * kKgPerLb; ///< JP-8.

constexpr std::array<std::string_view, kStationCount> kStationNames{
    {"1", "2", "3", "4", "5", "6", "7", "8", "9", "5L", "5R", "CFT"}};
/// From the middle of the aircraft to the store, left positive; measured on the 3D model.
constexpr std::array<double, kStationCount> kStationLeftM{
    {5.05, 3.72, 2.62, 1.70, 0.0, -1.70, -2.62, -3.72, -5.05, 0.78, -0.78, 0.0}};

/// Frontal area times a drag coefficient for body and fins.
constexpr double drag_area(double diameter_m, double coefficient) {
    return std::numbers::pi / 4.0 * diameter_m * diameter_m * coefficient;
}

constexpr std::array<StoreType, 18> kTypes{{
    {"AIM-9M", "Sidewinder, short range", StoreRole::kAirToAir, Guidance::kInfrared, 190 * kKgPerLb, 0.0,
     drag_area(0.127, 0.6)},
    {"AIM-9X", "Sidewinder, high off-boresight", StoreRole::kAirToAir, Guidance::kInfrared, 186 * kKgPerLb,
     0.0, drag_area(0.127, 0.5)},
    {"AIM-120C", "AMRAAM, beyond visual range", StoreRole::kAirToAir, Guidance::kRadar, 356 * kKgPerLb, 0.0,
     drag_area(0.178, 0.4)},
    {"GBU-12", "Paveway II, 500 lb class", StoreRole::kAirToGround, Guidance::kLaser, 510 * kKgPerLb, 0.0,
     drag_area(0.273, 0.45)},
    {"GBU-24", "Paveway III, 2,000 lb class", StoreRole::kAirToGround, Guidance::kLaser, 2315 * kKgPerLb, 0.0,
     drag_area(0.457, 0.35)},
    {"GBU-31", "JDAM, 2,000 lb class", StoreRole::kAirToGround, Guidance::kSatellite, 2036 * kKgPerLb, 0.0,
     drag_area(0.457, 0.30)},
    {"GBU-38", "JDAM, 500 lb class", StoreRole::kAirToGround, Guidance::kSatellite, 558 * kKgPerLb, 0.0,
     drag_area(0.273, 0.35)},
    {"GBU-54", "Laser JDAM, 500 lb class", StoreRole::kAirToGround, Guidance::kLaserSatellite, 580 * kKgPerLb,
     0.0, drag_area(0.273, 0.38)},
    {"MK-82", "General purpose, 500 lb class", StoreRole::kAirToGround, Guidance::kNone, 500 * kKgPerLb, 0.0,
     drag_area(0.273, 0.30)},
    {"AGM-65D", "Maverick, imaging infrared", StoreRole::kAirToGround, Guidance::kInfrared, 485 * kKgPerLb,
     0.0, drag_area(0.305, 0.45)},
    {"AGM-88C", "HARM, against radars", StoreRole::kAirToGround, Guidance::kAntiRadiation, 800 * kKgPerLb,
     0.0, drag_area(0.254, 0.45)},
    {"TANK 370", "External tank, 370 gal", StoreRole::kFuel, Guidance::kNone, 185.0, 370 * kKgPerGallon,
     drag_area(0.67, 0.24)},
    {"TANK 300", "Centreline tank, 300 gal", StoreRole::kFuel, Guidance::kNone, 150.0, 300 * kKgPerGallon,
     drag_area(0.60, 0.24)},
    {"CFT", "Conformal tanks, 450 gal the pair", StoreRole::kFuel, Guidance::kNone, 900 * kKgPerLb,
     450 * kKgPerGallon, 0.012},
    {"ALQ-184", "Jamming pod", StoreRole::kPod, Guidance::kNone, 288.0, 0.0, drag_area(0.33, 0.4)},
    {"AN/AAQ-33", "Sniper targeting pod", StoreRole::kPod, Guidance::kLaser, 446 * kKgPerLb, 0.0,
     drag_area(0.30, 0.35)},
    {"AN/AAQ-28", "LITENING targeting pod", StoreRole::kPod, Guidance::kLaser, 440 * kKgPerLb, 0.0,
     drag_area(0.406, 0.25)},
    {"AN/ASQ-213", "HARM targeting system", StoreRole::kPod, Guidance::kAntiRadiation, 90 * kKgPerLb, 0.0,
     drag_area(0.20, 0.35)},
}};

constexpr const StoreType* type(std::string_view name) {
    return &*std::ranges::find(kTypes, name, &StoreType::name);
}

constexpr unsigned on(std::initializer_list<Station> stations) {
    unsigned bits = 0;
    for (const Station station : stations) {
        bits |= 1U << static_cast<unsigned>(station);
    }
    return bits;
}
using enum Station;
constexpr unsigned kMissile = on({k1, k2, k3, k7, k8, k9});
constexpr unsigned kHeavy = on({k3, k4, k6, k7});
constexpr unsigned kOuter = on({k3, k7});
constexpr double kTerKg = 93 * kKgPerLb;
constexpr double kTerDrag = 0.030;

constexpr std::array<StoreFit, 23> kFits{{
    {"-", nullptr, 0, "", 0.0, 0.0, on({k1, k2, k3, k4, k5, k6, k7, k8, k9, k5L, k5R, kShoulders}), true},
    {"AIM-9M", type("AIM-9M"), 1, "", 0.0, 0.0, kMissile, true},
    {"AIM-9X", type("AIM-9X"), 1, "", 0.0, 0.0, kMissile, true},
    {"AIM-120C", type("AIM-120C"), 1, "", 0.0, 0.0, kMissile, true},
    {"2xAIM-9X", type("AIM-9X"), 2, "TWIN RAIL", 60.0, 0.012, kOuter, false},
    {"GBU-12", type("GBU-12"), 1, "", 0.0, 0.0, kHeavy, true},
    {"2xGBU-12", type("GBU-12"), 2, "TER-9/A", kTerKg, kTerDrag, kOuter, true},
    {"GBU-24", type("GBU-24"), 1, "", 0.0, 0.0, kHeavy, true},
    {"GBU-31", type("GBU-31"), 1, "", 0.0, 0.0, kHeavy, true},
    {"GBU-38", type("GBU-38"), 1, "", 0.0, 0.0, kHeavy, true},
    {"2xGBU-38", type("GBU-38"), 2, "BRU-57", 265 * kKgPerLb, 0.020, kOuter, true},
    {"GBU-54", type("GBU-54"), 1, "", 0.0, 0.0, kHeavy, true},
    {"MK-82", type("MK-82"), 1, "", 0.0, 0.0, kHeavy, true},
    {"3xMK-82", type("MK-82"), 3, "TER-9/A", kTerKg, kTerDrag, kHeavy, true},
    {"AGM-65D", type("AGM-65D"), 1, "LAU-117", 135 * kKgPerLb, 0.010, kOuter, true},
    {"AGM-88C", type("AGM-88C"), 1, "LAU-118", 120 * kKgPerLb, 0.008, kOuter, true},
    {"TANK370", type("TANK 370"), 1, "", 0.0, 0.0, on({k4, k6}), true},
    {"TANK300", type("TANK 300"), 1, "", 0.0, 0.0, on({k5}), true},
    {"ALQ-184", type("ALQ-184"), 1, "", 0.0, 0.0, on({k5}), true},
    {"SNIPER", type("AN/AAQ-33"), 1, "", 0.0, 0.0, on({k5R}), true},
    {"LITENING", type("AN/AAQ-28"), 1, "", 0.0, 0.0, on({k5R}), true},
    {"HTS", type("AN/ASQ-213"), 1, "", 0.0, 0.0, on({k5L}), true},
    {"CFT", type("CFT"), 1, "", 0.0, 0.0, on({kShoulders}), true},
}};

Loadout made(std::initializer_list<std::pair<Station, std::string_view>> choices) {
    Loadout loadout;
    for (const auto& [station, code] : choices) {
        loadout.set(station, *std::ranges::find(kFits, code, &StoreFit::code));
    }
    return loadout;
}

bool laser_designator(const Loadout& loadout) {
    return loadout.at(k5R).type != nullptr;
}

} // namespace

std::string_view name_of(Station station) {
    return kStationNames.at(static_cast<std::size_t>(station));
}

std::span<const StoreFit> store_fits() {
    return kFits;
}

void Loadout::set(Station station, const StoreFit& fit) {
    if ((fit.stations & on({station})) != 0) {
        const auto found = std::ranges::find(kFits, fit.code, &StoreFit::code);
        fits_.at(static_cast<std::size_t>(station)) = static_cast<std::size_t>(found - kFits.begin());
    }
}

void Loadout::cycle(Station station, int direction) {
    std::size_t& fit = fits_.at(static_cast<std::size_t>(station));
    do {
        fit = (fit + kFits.size() + (direction > 0 ? 1 : kFits.size() - 1)) % kFits.size();
    } while ((kFits.at(fit).stations & on({station})) == 0);
}

int Loadout::count(std::string_view type_name) const {
    int total = 0;
    for (const std::size_t index : fits_) {
        const StoreFit& fit = kFits.at(index);
        total += fit.type != nullptr && fit.type->name == type_name ? fit.count : 0;
    }
    return total;
}

double Loadout::mass_kg() const {
    double total = 0.0;
    for (const std::size_t index : fits_) {
        const StoreFit& fit = kFits.at(index);
        total += fit.type != nullptr ? fit.count * fit.type->mass_kg + fit.rack_mass_kg : 0.0;
    }
    return total;
}

double Loadout::fuel_kg() const {
    double total = 0.0;
    for (const std::size_t index : fits_) {
        const StoreFit& fit = kFits.at(index);
        total += fit.type != nullptr ? fit.count * fit.type->fuel_kg : 0.0;
    }
    return total;
}

double Loadout::drag_area_m2() const {
    double total = 0.0;
    for (const std::size_t index : fits_) {
        const StoreFit& fit = kFits.at(index);
        total += fit.type != nullptr ? fit.count * fit.type->drag_area_m2 + fit.rack_drag_area_m2 : 0.0;
    }
    return total;
}

double Loadout::left_heavy_n_m() const {
    double moment = 0.0;
    for (std::size_t i = 0; i < kStationCount; ++i) {
        const StoreFit& fit = kFits.at(fits_.at(i));
        if (fit.type != nullptr) {
            const double mass = fit.count * (fit.type->mass_kg + fit.type->fuel_kg) + fit.rack_mass_kg;
            moment += mass * simulation::kStandardGravityM_s2 * kStationLeftM.at(i);
        }
    }
    return moment;
}

bool Loadout::category_three() const {
    // Air-to-ground stores and wing tanks. A centreline tank, pods and missiles stay in CAT I.
    return std::ranges::any_of(std::array{k3, k4, k6, k7}, [this](Station station) {
        const StoreFit& fit = at(station);
        return fit.type != nullptr && fit.type->role != StoreRole::kAirToAir;
    });
}

std::span<const LoadoutPreset> loadout_presets() {
    static const std::array<LoadoutPreset, 8> presets{{
        {"dca", "DCA", "Defensive counterair: long and short range missiles",
         made({{k1, "AIM-120C"},
               {k2, "AIM-9X"},
               {k3, "AIM-120C"},
               {k7, "AIM-120C"},
               {k8, "AIM-9X"},
               {k9, "AIM-120C"}})},
        {"bags", "2-BAG CAP", "Combat air patrol with two wing tanks",
         made({{k1, "AIM-120C"},
               {k2, "AIM-9X"},
               {k3, "AIM-120C"},
               {k4, "TANK370"},
               {k6, "TANK370"},
               {k7, "AIM-120C"},
               {k8, "AIM-9X"},
               {k9, "AIM-120C"}})},
        {"dogfight", "8X AIM-9X", "Close combat: eight Sidewinders and two wing tanks",
         made({{k1, "AIM-9X"},
               {k2, "AIM-9X"},
               {k3, "2xAIM-9X"},
               {k4, "TANK370"},
               {k6, "TANK370"},
               {k7, "2xAIM-9X"},
               {k8, "AIM-9X"},
               {k9, "AIM-9X"}})},
        {"lgb", "LGB STRIKE", "Four laser-guided bombs with their targeting pod",
         made({{k1, "AIM-120C"},
               {k2, "AIM-9X"},
               {k3, "2xGBU-12"},
               {k4, "TANK370"},
               {k5, "ALQ-184"},
               {k6, "TANK370"},
               {k7, "2xGBU-12"},
               {k8, "AIM-9X"},
               {k9, "AIM-120C"},
               {k5R, "SNIPER"}})},
        {"jdam", "JDAM STRIKE", "Two 2,000 lb satellite-guided bombs",
         made({{k1, "AIM-120C"},
               {k2, "AIM-9X"},
               {k3, "GBU-31"},
               {k4, "TANK370"},
               {k5, "ALQ-184"},
               {k6, "TANK370"},
               {k7, "GBU-31"},
               {k8, "AIM-9X"},
               {k9, "AIM-120C"},
               {k5R, "SNIPER"}})},
        {"sead", "SEAD", "Suppression of air defences: HARM and its targeting system",
         made({{k1, "AIM-120C"},
               {k2, "AIM-120C"},
               {k3, "AGM-88C"},
               {k4, "TANK370"},
               {k5, "ALQ-184"},
               {k6, "TANK370"},
               {k7, "AGM-88C"},
               {k8, "AIM-120C"},
               {k9, "AIM-120C"},
               {k5L, "HTS"},
               {k5R, "SNIPER"}})},
        {"cas", "CAS", "Close air support: Maverick, laser JDAM and conformal tanks",
         made({{k1, "AIM-120C"},
               {k2, "AIM-9X"},
               {k3, "AGM-65D"},
               {k4, "GBU-54"},
               {k5, "TANK300"},
               {k6, "GBU-54"},
               {k7, "AGM-65D"},
               {k8, "AIM-9X"},
               {k9, "AIM-120C"},
               {k5R, "LITENING"},
               {kShoulders, "CFT"}})},
        {"clean", "CLEAN", "Nothing but fuel inside", Loadout{}},
    }};
    return presets;
}

std::string text_of(const Loadout& loadout) {
    std::string text;
    for (std::size_t i = 0; i < kStationCount; ++i) {
        const auto station = static_cast<Station>(i);
        if (loadout.at(station).type != nullptr) {
            text +=
                std::format("{}{}={}", text.empty() ? "" : ",", name_of(station), loadout.at(station).code);
        }
    }
    return text.empty() ? "clean" : text;
}

core::Result<Loadout> loadout_from_text(std::string_view text) {
    if (const auto preset = std::ranges::find(loadout_presets(), text, &LoadoutPreset::id);
        preset != loadout_presets().end()) {
        return preset->loadout;
    }
    Loadout loadout;
    while (!text.empty()) {
        const std::string_view part = text.substr(0, text.find(','));
        text.remove_prefix(std::min(part.size() + 1, text.size()));
        const std::size_t equals = part.find('=');
        const auto station = std::ranges::find(kStationNames, part.substr(0, equals));
        const auto fit = std::ranges::find(
            kFits, equals == std::string_view::npos ? "" : part.substr(equals + 1), &StoreFit::code);
        if (station == kStationNames.end() || fit == kFits.end()) {
            return core::Error{
                std::format("'{}' is neither a loadout such as dca nor a station with its store, such as "
                            "3=2xGBU-12",
                            part)};
        }
        const auto place = static_cast<Station>(station - kStationNames.begin());
        if ((fit->stations & on({place})) == 0) {
            return core::Error{std::format("Station {} cannot carry {}", *station, fit->code)};
        }
        loadout.set(place, *fit);
    }
    return loadout;
}

simulation::AircraftConfiguration with_loadout(simulation::AircraftConfiguration aircraft,
                                               const Loadout& loadout) {
    aircraft.payload_mass_kg += loadout.mass_kg();
    aircraft.fuel_capacity_kg += loadout.fuel_kg();
    aircraft.aero.cd_zero += loadout.drag_area_m2() / aircraft.aero.area_m2;
    if (loadout.category_three()) {
        // Pilots' forums give 16 to 18 degrees and 40% less roll; the flight manual was not at hand.
        aircraft.response.alpha_limit_rad = std::min(aircraft.response.alpha_limit_rad, glm::radians(17.0));
        aircraft.response.roll_rad_s *= 0.6;
    }
    return aircraft;
}

double takeoff_mass_kg(const simulation::AircraftConfiguration& clean, const Loadout& loadout) {
    return clean.empty_mass_kg + clean.payload_mass_kg + clean.fuel_capacity_kg + loadout.mass_kg() +
           loadout.fuel_kg();
}

std::vector<LoadoutRemark> remarks(const simulation::AircraftConfiguration& clean, const Loadout& loadout) {
    std::vector<LoadoutRemark> found;
    const double over_kg = takeoff_mass_kg(clean, loadout) - kMaxTakeoffMassKg;
    if (over_kg > 0.0) {
        found.push_back(
            {std::format("OVER MAX TAKEOFF WEIGHT BY {:.0f} LB", std::ceil(over_kg / kKgPerLb)), true});
    }
    bool laser = false;
    bool unfielded = false;
    for (std::size_t i = 0; i < kStationCount; ++i) {
        const StoreFit& fit = loadout.at(static_cast<Station>(i));
        laser = laser ||
                (fit.type != nullptr && fit.type->role == StoreRole::kAirToGround &&
                 (fit.type->guidance == Guidance::kLaser || fit.type->guidance == Guidance::kLaserSatellite));
        unfielded = unfielded || !fit.in_service;
    }
    if (laser && !laser_designator(loadout)) {
        found.push_back({"LASER-GUIDED BOMBS WITHOUT A TARGETING POD ON 5R", false});
    }
    // Less than one Sidewinder on a wing tip is not worth a word: 186 lb at 16.6 ft.
    if (const double foot_pounds = loadout.left_heavy_n_m() / 1.3558179483; std::abs(foot_pounds) > 3'000.0) {
        found.push_back(
            {std::format("ASYMMETRIC: {} WING HEAVY, {:.0f} LB FT", foot_pounds > 0.0 ? "LEFT" : "RIGHT",
                         std::round(std::abs(foot_pounds) / 100.0) * 100.0),
             false});
    }
    if (unfielded) {
        found.push_back({"TWIN AIM-9 RAILS ARE NOT FIELDED ON THE F-16", false});
    }
    return found;
}

} // namespace circuit::aircraft
