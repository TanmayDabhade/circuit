#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_configuration.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::aircraft {

/// Where an F-16C carries things: stations 1 to 9 from the left wing tip to the right one, two places beside
/// the inlet, and the conformal tanks on its shoulders.
enum class Station : std::uint8_t { k1, k2, k3, k4, k5, k6, k7, k8, k9, k5L, k5R, kShoulders, kCount };
inline constexpr std::size_t kStationCount = static_cast<std::size_t>(Station::kCount);

/// "1" to "9", "5L", "5R" or "CFT".
std::string_view name_of(Station station);

enum class StoreRole : std::uint8_t { kAirToAir, kAirToGround, kFuel, kPod };
/// How a bomb or missile finds its target.
enum class Guidance : std::uint8_t {
    kNone,
    kInfrared,
    kRadar,
    kLaser,
    kSatellite,
    kLaserSatellite,
    kAntiRadiation
};

/// One kind of thing to hang on the aircraft. docs/reference/F16C_STORES.md has the sources.
struct StoreType {
    std::string_view name; ///< "AIM-9X"
    std::string_view description;
    StoreRole role = StoreRole::kAirToAir;
    Guidance guidance = Guidance::kNone;
    double mass_kg = 0.0; ///< Without fuel.
    double fuel_kg = 0.0;
    double drag_area_m2 = 0.0; ///< Drag divided by dynamic pressure.
};

/// One or more stores with what holds them: a choice for a station.
struct StoreFit {
    std::string_view code;           ///< For files and the command line; never changes. "2xGBU-12"
    const StoreType* type = nullptr; ///< Null for an empty station.
    int count = 0;
    std::string_view rack; ///< "TER-9/A", or empty for a plain pylon.
    double rack_mass_kg = 0.0;
    double rack_drag_area_m2 = 0.0;
    unsigned stations = 0;  ///< A bit for each Station that takes it.
    bool in_service = true; ///< False for a combination that no air force flies.
};

/// All fits. The first one is the empty station.
std::span<const StoreFit> store_fits();

/// What hangs on each station.
class Loadout {
public:
    const StoreFit& at(Station station) const {
        return store_fits()[fits_.at(static_cast<std::size_t>(station))];
    }
    /// Does nothing if the station cannot carry it.
    void set(Station station, const StoreFit& fit);
    /// The next choice that the station can carry, before the first comes the last.
    void cycle(Station station, int direction);

    int count(std::string_view type_name) const;
    double mass_kg() const; ///< With racks, without fuel.
    double fuel_kg() const; ///< In external tanks.
    double drag_area_m2() const;
    /// How far the left wing is heavier than the right one, tanks full. Not simulated, but the pilot would
    /// trim it.
    double left_heavy_n_m() const;
    /// Heavy loads need the STORES CONFIG switch at CAT III: less angle of attack and roll rate.
    bool category_three() const;

    bool operator==(const Loadout&) const = default;

private:
    std::array<std::size_t, kStationCount> fits_{};
};

struct LoadoutPreset {
    std::string_view id;   ///< For the command line.
    std::string_view name; ///< "LGB STRIKE"
    std::string_view purpose;
    Loadout loadout;
};
std::span<const LoadoutPreset> loadout_presets();

/// "1=AIM-120C,2=AIM-9X", without empty stations; "clean" for none.
std::string text_of(const Loadout& loadout);
/// Reads that, or the id of a preset.
core::Result<Loadout> loadout_from_text(std::string_view text);

/// The aircraft with these stores and full tanks.
simulation::AircraftConfiguration with_loadout(simulation::AircraftConfiguration aircraft,
                                               const Loadout& loadout);

/// Of an F-16C Block 50, 42,300 lb.
inline constexpr double kMaxTakeoffMassKg = 19'187.0;
/// Full of fuel, with these stores.
double takeoff_mass_kg(const simulation::AircraftConfiguration& clean, const Loadout& loadout);

/// What the ground crew would say about it, the most serious first. A `forbidden` one keeps it on the ground.
struct LoadoutRemark {
    std::string text;
    bool forbidden = false;
};
std::vector<LoadoutRemark> remarks(const simulation::AircraftConfiguration& clean, const Loadout& loadout);

} // namespace circuit::aircraft
