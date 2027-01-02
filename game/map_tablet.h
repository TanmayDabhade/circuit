#pragma once

#include "engine/core/image.h"
#include "engine/input/input_state.h"
#include "game/chart.h"
#include "simulation/aircraft_state.h"
#include "world/terrain_function.h"

#include <chrono>
#include <cstddef>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace circuit::game {

/// The player's own aircraft, as far as the map cares.
struct Ownship {
    world::MapPositionKm position_km{0.0};
    double heading_rad = 0.0;
    double altitude_ft = 0.0;
    double ground_speed_kt = 0.0;
    double fuel_lb = 0.0;
};

Ownship ownship(const simulation::AircraftState& state);

/// Another player.
struct MapContact {
    std::string callsign;
    world::MapPositionKm position_km{0.0};
    double heading_rad = 0.0;
    double altitude_ft = 0.0;
    Side side = Side::kNeutral;
    bool ship = false; ///< And no aircraft; without an altitude.
};

/// What the player chose on the tablet.
struct DestinationChoice {
    /// Of the world's list. Nothing: no destination any more.
    std::optional<std::size_t> airfield;
    std::optional<Arrival> arrival; ///< Nothing: whichever suits.
    bool ship = false;              ///< The aircraft carrier, and no airfield.
};

/// A change of the points the player adds to the route.
struct PointChoice {
    std::optional<world::MapPositionKm> add; ///< Nothing: the last one goes.
};

/// The tablet on the pilot's left knee: an area chart, the diagram of the chosen airfield and its data. It
/// takes input and draws itself, without a window. The picture is in three kinds of parts, so that little is
/// drawn again in flight: the chart, the lines of text below it, and one small symbol for each aircraft.
class MapTablet {
public:
    /// `world` must outlive it. The airfield of departure is chosen at first.
    MapTablet(const world::TerrainFunction& world, const world::Airfield& departure);

    void toggle();
    void close() { open_ = false; }
    bool is_open() const { return open_; }
    /// Where it ends, if it is open.
    float right_px(glm::uvec2 window_px) const { return whole(window_px).to.x; }

    /// Once per frame. True if the mouse is busy with the tablet, so nothing else may use it.
    bool update(const input::InputState& input, glm::uvec2 window_px);
    void show(const Ownship& own, std::vector<MapContact> contacts);
    /// The route being flown; null for none.
    void show_route(const RouteFollower* route);
    /// The choice since the last call, if there was one.
    std::optional<DestinationChoice> take_choice() { return std::exchange(choice_, std::nullopt); }

    std::optional<PointChoice> take_point_choice() { return std::exchange(point_choice_, std::nullopt); }
    /// Whether the ship can be a destination: for an aircraft with a hook.
    void offer_ship(bool offered) { ship_offered_ = offered; }

    struct Part {
        core::Image image;
        glm::ivec2 left_top_px{0};
    };
    /// The case with the chart, if it changed since the last call.
    std::optional<Part> chart(glm::uvec2 window_px);
    /// The text below, if it would read differently.
    std::optional<Part> readout(glm::uvec2 window_px);
    /// The own aircraft first. Only what is on the chart.
    std::vector<Part> symbols(glm::uvec2 window_px) const;

    enum class Page { kArea, kDiagram, kData };
    Page page() const { return page_; }
    const world::Airfield& airfield() const { return world_->airfields().at(selected_); }

private:
    /// Pixels of the window.
    struct Rectangle {
        glm::vec2 from{0.0F};
        glm::vec2 to{0.0F};
        bool contains(glm::vec2 point) const;
    };
    enum class Button {
        kArea,
        kDiagram,
        kData,
        kClose,
        kCloser,
        kFarther,
        kOwnship,
        kFlyThere,
        kPattern,
        kStraightIn,
        kClear,
        kAddPoints,
        kRemovePoint
    };
    struct Placed {
        Button button = Button::kArea;
        Rectangle place;
    };
    float capital_px(glm::uvec2 window_px) const;
    Rectangle whole(glm::uvec2 window_px) const;
    Rectangle screen(glm::uvec2 window_px) const; ///< The chart in it.
    std::vector<Placed> buttons(glm::uvec2 window_px) const;
    ChartView view(glm::uvec2 window_px) const;
    core::Image data_page(glm::uvec2 size_px, float capital) const;
    std::vector<std::string> readout_lines() const;
    void press(Button button);
    void zoom(double factor, const world::MapPositionKm& fixed);

    const world::TerrainFunction* world_;
    ReliefPicture relief_;
    bool open_ = false;
    Page page_ = Page::kArea;
    std::size_t selected_ = 0;
    /// Of the chosen airfield, or the ship.
    std::string_view chosen() const { return ship_ ? kShipIdent : std::string_view(airfield().ident); }
    world::MapPositionKm chosen_km() const;
    /// Whether that is where the route leads.
    bool is_destination() const { return route_ && route_->destination == chosen(); }
    const MapContact* ship_contact() const;

    Ownship own_;
    std::optional<Route> route_;
    std::size_t next_point_ = 0;
    std::optional<DestinationChoice> choice_;
    std::optional<PointChoice> point_choice_;
    bool ship_offered_ = false;
    bool ship_ = false;    ///< Chosen instead of the airfield.
    bool adding_ = false;  ///< A click on the chart adds a point.
    bool placing_ = false; ///< The button went down there and has not dragged the chart.
    std::vector<MapContact> contacts_;
    world::MapPositionKm centre_km_{0.0};
    double width_km_ = 120.0;          ///< Of the ground across the chart.
    glm::dvec2 diagram_shift_km_{0.0}; ///< From the middle of the airfield.
    double diagram_closer_ = 1.0;      ///< Than the view of the whole airfield.
    bool follow_ = true;               ///< The chart moves on when the own aircraft comes near its edge.
    bool dragging_ = false;
    float dragged_px_ = 0.0F;
    glm::vec2 last_pointer_px_{0.0F};
    bool changed_ = true;
    glm::uvec2 drawn_for_px_{0};
    std::vector<std::string> shown_lines_;
    glm::uvec2 readout_for_px_{0};
};

} // namespace circuit::game
