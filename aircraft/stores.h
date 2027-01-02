#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_configuration.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec3.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::aircraft {

/// Places where an aircraft can carry something, numbered from the left. Which there are, and what they are
/// called, is up to its Carriage. The names here are those of the F-16C: stations 1 to 9 from the left wing
/// tip to the right one, two places beside the inlet, and the conformal tanks on its shoulders.
enum class Station : std::uint8_t { k1, k2, k3, k4, k5, k6, k7, k8, k9, k5L, k5R, kShoulders, kCount };
/// No aircraft has more.
inline constexpr std::size_t kStationCount = static_cast<std::size_t>(Station::kCount);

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

/// One kind of thing to hang on the aircraft. docs/reference/F16C_STORES.md and the documents of
/// the other aircraft have the sources.
struct StoreType {
    std::string_view name; ///< "AIM-9X"
    std::string_view description;
    StoreRole role = StoreRole::kAirToAir;
    Guidance guidance = Guidance::kNone;
    double mass_kg = 0.0; ///< Without fuel.
    double fuel_kg = 0.0;
    double drag_area_m2 = 0.0; ///< Drag divided by dynamic pressure.
    bool guided_bomb() const { return role == StoreRole::kAirToGround && name.starts_with("GBU-"); }
};

/// One or more stores with what holds them: a choice for a station.
struct StoreFit {
    std::string_view code;           ///< For files and the command line; never changes. "2xGBU-12"
    const StoreType* type = nullptr; ///< Null for an empty station.
    int count = 0;
    std::string_view rack; ///< "TER-9/A", or empty for a plain pylon.
    double rack_mass_kg = 0.0;
    double rack_drag_area_m2 = 0.0;
    unsigned stations = 0;        ///< A bit for each Station that takes it.
    std::string_view remark = ""; ///< What the ground crew would say, such as that no air force flies it.
};

/// How a station holds what hangs there.
enum class Mounting : std::uint8_t {
    kPylon,
    kWingTip, ///< Beside a rail at the wing tip.
    kSide,    ///< Close against the side of the fuselage.
    kBay,     ///< Inside, where there is no drag.
    kRow,     ///< One behind another along the lower edge of a conformal tank; from four on in two rows.
    kSkin,    ///< Part of the aircraft's outline.
};
struct StationPlace {
    std::string_view name;
    double left_m = 0.0;    ///< From the middle of the aircraft to the store.
    glm::dvec3 hook_m{0.0}; ///< The end of the pylon or rail and the middle of the store, in body axes.
    Mounting mounting = Mounting::kPylon;
    double pylon_m = 0.0; ///< Height of a pylon that is only there with a store.
    /// Where its top begins, from the hook. Behind the hinge of the leading edge flap, which would drop onto
    /// it.
    double pylon_front_m = -1.35;
};

struct LoadoutPreset;
/// What one type of aircraft can carry and where.
struct Carriage {
    std::string_view aircraft_id;
    std::span<const StationPlace> stations;
    std::span<const StoreFit> fits; ///< The first one is the empty station.
    double max_takeoff_mass_kg = 0.0;
    std::optional<Station> laser_pod; ///< Where the pod hangs that guides laser-guided bombs.
    unsigned category_three = 0;      ///< Stations whose heavy stores limit an F-16.
    std::span<const LoadoutPreset> (*presets)() = nullptr;
    std::string_view example; ///< A station with its store, as on the command line.
};
/// Of the F-16C for an aircraft whose stores are not known; such an aircraft cannot be flown in the game.
const Carriage& carriage_of(std::string_view aircraft_id);

/// What hangs on each station.
class Loadout {
public:
    /// Nothing on an F-16C.
    Loadout() : Loadout(carriage_of("f16c")) {}
    explicit Loadout(const Carriage& carriage) : carriage_(&carriage) {}

    const Carriage& carriage() const { return *carriage_; }
    /// For all stations of the carriage: 0 to the number of its stations - 1.
    std::size_t station_count() const { return carriage_->stations.size(); }
    std::string_view name_of(Station station) const {
        return carriage_->stations[static_cast<std::size_t>(station)].name;
    }
    const StoreFit& at(Station station) const {
        return carriage_->fits[fits_.at(static_cast<std::size_t>(station))];
    }
    /// Does nothing if the station cannot carry it.
    void set(Station station, const StoreFit& fit);
    /// The next choice that the station can carry, before the first comes the last.
    void cycle(Station station, int direction);

    /// Fit describes the installed rack. Remaining counts exclude launched rounds.
    int remaining(Station station) const {
        return at(station).count - released_.at(static_cast<std::size_t>(station));
    }
    bool release_missile(Station station);
    bool release_bomb(Station station);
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
    std::array<int, kStationCount> released_{};
    const Carriage* carriage_; ///< One of a fixed few, never null.
    std::array<std::size_t, kStationCount> fits_{};
};

struct LoadoutPreset {
    std::string_view id;   ///< For the command line.
    std::string_view name; ///< "LGB STRIKE"
    std::string_view purpose;
    Loadout loadout;
};
/// The first one is what a flight begins with.
std::span<const LoadoutPreset> loadout_presets(const Carriage& carriage = carriage_of("f16c"));

/// "1=AIM-120C,2=AIM-9X", without empty stations; "clean" for none.
std::string text_of(const Loadout& loadout);
/// Reads that, or the id of a preset.
core::Result<Loadout> loadout_from_text(std::string_view text,
                                        const Carriage& carriage = carriage_of("f16c"));

/// The aircraft with these stores and full tanks.
simulation::AircraftConfiguration with_loadout(simulation::AircraftConfiguration aircraft,
                                               const Loadout& loadout);

/// Full of fuel, with these stores.
double takeoff_mass_kg(const simulation::AircraftConfiguration& clean, const Loadout& loadout);

/// What the ground crew would say about it, the most serious first. A `forbidden` one keeps it on the ground.
struct LoadoutRemark {
    std::string text;
    bool forbidden = false;
};
std::vector<LoadoutRemark> remarks(const simulation::AircraftConfiguration& clean, const Loadout& loadout);

} // namespace circuit::aircraft
