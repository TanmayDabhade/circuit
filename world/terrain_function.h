#pragma once

#include "engine/core/result.h"
#include "simulation/geodesy.h"

#include <filesystem>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace circuit::world {

/// A place on the map: kilometres east (x) and SOUTH (y) of the north-west corner. The map is 1,024 by 896
/// km, centred on 0 N, 150 W. Places outside it are deep sea.
using MapPositionKm = glm::dvec2;

inline constexpr MapPositionKm kMapSizeKm{1024.0, 896.0};
/// The highest of the small hills.
inline constexpr double kHillsM = 80.0;
/// No ground is higher: mountains have a base of 600 m, a relief of 1,800 m and a shore of 2.5 m.
inline constexpr double kHighestGroundM = 2402.5 + kHillsM;

MapPositionKm map_from_geodetic(const simulation::GeodeticPosition& position);
simulation::GeodeticPosition geodetic_from_map(const MapPositionKm& position, double height_m);

struct Airfield {
    std::string ident;
    std::string name;
    MapPositionKm centre_km{0.0};
    double elevation_m = 0.0;
    double heading_rad = 0.0; ///< True heading of the first runway designator.
    double length_m = 0.0;
    int stands = 0;
    int apron_side = 1; ///< 1: right of the runway along its heading, -1: left.

    double runway_width_m() const { return length_m > 2000.0 ? 45.0 : 30.0; }
};

struct TerrainSample {
    double height_m = 0.0; ///< Above mean sea level. 0 on water.
    double hills_m = 0.0;  ///< The part of it that the reference simulator does not have.
    bool water = false;
    double forest = 0.0; ///< 0 to 1.
    double desert = 0.0; ///< 0 to 1.
};

/// The generated world: the same place gives the same ground, computed from two small maps, seeded noise and
/// the list of airfields, which it levels. Heights may differ by up to 1 cm between platforms.
///
/// Physics must not ask this directly but the triangles built from it, or wheels sink into the picture.
class TerrainFunction {
public:
    /// Reads world.txt, strait.txt and airfields.txt from `folder`.
    static core::Result<TerrainFunction> load(const std::filesystem::path& folder);

    /// Safe to call from several threads at once.
    TerrainSample at(const MapPositionKm& position) const;

    /// True only if the whole rectangle is certainly water. Looks at the maps, not at samples, so no island
    /// is missed.
    bool open_sea(const MapPositionKm& north_west, const MapPositionKm& south_east) const;

    const std::vector<Airfield>& airfields() const { return airfields_; }

private:
    /// What a map character stands for; mixed between cells. `land` is -1 in deep sea, 0 at the waterline, 1
    /// inland.
    struct Country {
        double land = 0.0;
        double base_m = 0.0;
        double relief_m = 0.0;
        double ridged = 0.0;
        double forest = 0.0;
        double desert = 0.0;

        void add(const Country& other, double weight);
    };

    struct Map {
        int columns = 0;
        int rows = 0;
        glm::dvec2 cell_km{1.0};
        std::vector<Country> cells; ///< Row by row from the north-west.

        /// Smooth mixture of the nine cells around a place, in km from this map's corner.
        Country sample(const glm::dvec2& position_km) const;
        /// Whether any cell that sample() mixes for a place in this rectangle is more than water.
        bool has_land(const glm::dvec2& from_km, const glm::dvec2& to_km) const;
    };

    static core::Result<Map> load_map(const std::filesystem::path& path, int columns, int rows,
                                      const glm::dvec2& size_km);
    static core::Result<std::vector<Airfield>> load_airfields(const std::filesystem::path& path);
    Country country_at(const MapPositionKm& position) const;

    Map world_;
    Map strait_; ///< A finer map of the middle.
    std::vector<Airfield> airfields_;
};

} // namespace circuit::world
