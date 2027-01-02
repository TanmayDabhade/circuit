#pragma once

#include "engine/core/image.h"
#include "game/route.h"
#include "game/text_canvas.h"
#include "world/terrain_function.h"

#include <chrono>
#include <cstddef>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// Which side an airfield belongs to, by the first letter of its identifier.
enum class Side { kBlue, kRed, kNeutral };
Side side_of(const world::Airfield& airfield);
/// "BLUE FORCE", "RED FORCE" or "NEUTRAL".
std::string_view name_of(Side side);
/// The colours of military maps: friends blue, enemies red, neutrals green. Dark enough for a light chart.
TextColor chart_color(Side side);

/// With a stroke through every zero, as on military displays and forms, so that none is read as an O.
std::string slashed(std::string_view text);
/// "N00 13.45 W150 38.62": degrees, minutes and hundredths.
std::string position_text(const world::MapPositionKm& position);

/// A part of the map on a picture, north up.
struct ChartView {
    world::MapPositionKm centre_km{0.0};
    double km_per_px = 1.0;
    glm::uvec2 size_px{1};

    glm::dvec2 px_from_map(const world::MapPositionKm& position) const;
    world::MapPositionKm map_from_px(const glm::dvec2& px) const;
};

struct BearingRange {
    double bearing_deg = 0.0; ///< True, above 0 up to 360.
    double range_nm = 0.0;
};
BearingRange bearing_range(const world::MapPositionKm& from, const world::MapPositionKm& to);

/// The ground as chart colours: height tints with shadows from the north-west. A fine picture takes a tenth
/// of a second, so it is computed a few milliseconds at a time; until it is ready a coarser one is shown.
class ReliefPicture {
public:
    /// `world` must outlive it.
    explicit ReliefPicture(const world::TerrainFunction& world);

    /// Asks for the picture of this view.
    void request(const ChartView& view);
    /// Computes for about `budget`. True if the picture just became ready.
    bool work(std::chrono::microseconds budget);
    bool ready() const { return !pending_; }

    TextColor color_at(const world::MapPositionKm& position) const;

private:
    struct Raster {
        world::MapPositionKm north_west_km{0.0};
        double km_per_cell = 1.0;
        int columns = 0;
        int rows = 0;
        std::vector<world::TerrainSample> samples;
        std::vector<glm::vec3> colors; ///< Empty until all samples are there.
    };
    void add_row(Raster& raster) const;
    static void paint(Raster& raster);
    static std::optional<glm::vec3> color_in(const Raster& raster, const world::MapPositionKm& position);

    const world::TerrainFunction* world_;
    Raster whole_; ///< The whole map, coarse.
    Raster fine_;
    std::optional<Raster> pending_;
    ChartView requested_;
};

struct ShipMark {
    world::MapPositionKm position_km{0.0};
    double course_rad = 0.0;
    bool selected = false; ///< The flight starts there.
};

/// A route on a chart, with the point that is next.
struct RouteMark {
    const Route* route = nullptr;
    std::size_t next = 0;
};

/// Relief, latitudes and longitudes, airfields, a ship, a route and a scale. `capital_px` is the height of
/// its letters.
core::Image area_chart(const ReliefPicture& relief, const ChartView& view,
                       const std::vector<world::Airfield>& airfields, std::size_t selected, float capital_px,
                       const std::optional<ShipMark>& ship = std::nullopt, const RouteMark& marked = {});

/// The nearest airfield to a point of an area chart, if one is within `reach_px`.
std::optional<std::size_t> airfield_at(const ChartView& view, const std::vector<world::Airfield>& airfields,
                                       const glm::dvec2& px, double reach_px);

/// The view that shows all of an airfield on its diagram.
ChartView diagram_view(const world::Airfield& airfield, glm::uvec2 size_px);
/// Runway, taxiways, stands and buildings from above, north up.
core::Image airfield_diagram(const world::Airfield& airfield, const ChartView& view, float capital_px);

} // namespace circuit::game
