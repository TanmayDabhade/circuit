#include "game/map_tablet.h"

#include "game/hud.h"
#include "game/panel.h"
#include "game/text_canvas.h"
#include "game/theme.h"
#include "simulation/geodesy.h"
#include "world/airport_buildings.h"
#include "world/airport_layout.h"
#include "world/airport_lights.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <string_view>
#include <utility>

namespace circuit::game {
namespace {

using namespace theme;

constexpr TextColor kCase{0.09F, 0.10F, 0.11F, 1.0F};

// All in heights of a capital.
constexpr float kWidth = 34.0F;
constexpr float kHeight = 47.0F;
constexpr float kBorder = 0.7F;
constexpr float kTabs = 3.2F;
constexpr float kReadout = 7.4F;

constexpr double kNearestKm = 12.0;
constexpr double kFarthestKm = 900.0;
constexpr double kClosestDiagram = 12.0;
constexpr double kFeetPerMetre = 1.0 / 0.3048;
constexpr std::chrono::microseconds kReliefBudget{3000};

std::string flight_level(double altitude_ft) {
    return std::format("{:03}", std::max(0L, std::lround(altitude_ft / 100.0)));
}

long whole_degrees(double heading_rad) {
    const long degrees = std::lround(glm::degrees(heading_rad)) % 360;
    return degrees <= 0 ? degrees + 360 : degrees;
}

glm::vec2 turned(glm::vec2 forward_right, double heading_rad) {
    const auto c = static_cast<float>(std::cos(heading_rad));
    const auto s = static_cast<float>(std::sin(heading_rad));
    const float forward = forward_right.x;
    const float right = forward_right.y;
    return {forward * s + right * c, -forward * c + right * s};
}

/// The own aircraft from above.
core::Image ownship_image(double heading_rad, float capital) {
    const auto side = static_cast<unsigned>(std::ceil(3.4F * capital));
    TextCanvas canvas({side, side});
    const glm::vec2 middle(static_cast<float>(side) / 2.0F);
    const auto stroke = [&](glm::vec2 from, glm::vec2 to, float width, const TextColor& color) {
        canvas.line(middle + turned(from, heading_rad) * capital, middle + turned(to, heading_rad) * capital,
                    width * capital, color);
    };
    for (const auto& [wider, color] : {std::pair{0.28F, TextColor{1.0F, 1.0F, 1.0F, 0.95F}},
                                       std::pair{0.0F, TextColor{0.02F, 0.10F, 0.32F, 1.0F}}}) {
        stroke({1.25F, 0.0F}, {-1.0F, 0.0F}, 0.26F + wider, color);
        stroke({0.35F, 0.0F}, {-0.35F, -1.0F}, 0.2F + wider, color);
        stroke({0.35F, 0.0F}, {-0.35F, 1.0F}, 0.2F + wider, color);
        stroke({-0.75F, 0.0F}, {-1.05F, -0.45F}, 0.18F + wider, color);
        stroke({-0.75F, 0.0F}, {-1.05F, 0.45F}, 0.18F + wider, color);
    }
    return canvas.image();
}

/// After MIL-STD-2525: a friendly aircraft is under a dome, a hostile one under a roof, a neutral one under a
/// square, all open below. A friendly ship is in a circle. The line shows where it goes. Its position is
/// `anchor_px` in the picture.
core::Image contact_image(const MapContact& contact, float capital, glm::ivec2& anchor_px) {
    const std::string height = contact.ship ? "" : slashed(flight_level(contact.altitude_ft));
    const float text = 0.75F * capital;
    const float width =
        3.4F * capital + std::max(print_width_px(contact.callsign, text), print_width_px(height, text));
    TextCanvas canvas(glm::uvec2(glm::ceil(glm::vec2(width, 3.4F * capital))));
    const glm::vec2 middle(1.7F * capital);
    anchor_px = glm::ivec2(middle);
    const TextColor color = chart_color(contact.side);
    const float line = 0.16F * capital;
    std::vector<glm::vec2> frame;
    if (contact.ship) {
        for (int i = 0; i <= 24; ++i) {
            const float angle = std::numbers::pi_v<float> * static_cast<float>(i) / 12.0F;
            frame.emplace_back(0.7F * std::cos(angle), 0.7F * std::sin(angle));
        }
    } else
        switch (contact.side) {
        case Side::kBlue:
            for (int i = 0; i <= 12; ++i) {
                const float angle = std::numbers::pi_v<float> * static_cast<float>(i) / 12.0F;
                frame.emplace_back(-0.7F * std::cos(angle), 0.3F - 0.9F * std::sin(angle));
            }
            break;
        case Side::kRed:
            frame = {{-0.7F, 0.35F}, {-0.7F, -0.1F}, {0.0F, -0.8F}, {0.7F, -0.1F}, {0.7F, 0.35F}};
            break;
        case Side::kNeutral:
            frame = {{-0.65F, 0.35F}, {-0.65F, -0.65F}, {0.65F, -0.65F}, {0.65F, 0.35F}};
            break;
        }
    for (const auto& [wider, shade] :
         {std::pair{0.22F * capital, TextColor{1.0F, 1.0F, 1.0F, 0.9F}}, std::pair{0.0F, color}}) {
        for (std::size_t i = 1; i < frame.size(); ++i) {
            canvas.line(middle + frame[i - 1] * capital, middle + frame[i] * capital, line + wider, shade);
        }
        canvas.line(middle, middle + turned({1.5F, 0.0F}, contact.heading_rad) * capital, line + wider,
                    shade);
    }
    const glm::vec2 from(3.1F * capital, 0.75F * capital);
    canvas.fill(from - 0.25F * capital, {width, from.y + (contact.ship ? 1.0F : 2.1F) * capital},
                {0.97F, 0.97F, 0.94F, 0.8F});
    canvas.print(from, text, contact.callsign, color);
    canvas.print(from + glm::vec2(0.0F, 1.1F * capital), text, height, color);
    return canvas.image();
}

} // namespace

Ownship ownship(const simulation::AircraftState& state) {
    constexpr double kPoundsPerKilogram = 1.0 / 0.45359237;
    const Instruments now = instruments(state);
    return {world::map_from_geodetic(simulation::geodetic_from_ecef(state.position_ecef_m)),
            glm::radians(static_cast<double>(now.heading_deg)), now.altitude_ft, now.speed_kt,
            state.fuel_kg * kPoundsPerKilogram};
}

bool MapTablet::Rectangle::contains(glm::vec2 point) const {
    return point.x >= from.x && point.y >= from.y && point.x < to.x && point.y < to.y;
}

MapTablet::MapTablet(const world::TerrainFunction& world, const world::Airfield& departure)
    : world_(&world), relief_(world), centre_km_(departure.centre_km) {
    const auto& airfields = world.airfields();
    const auto found = std::ranges::find(airfields, departure.ident, &world::Airfield::ident);
    selected_ = found == airfields.end() ? 0 : static_cast<std::size_t>(found - airfields.begin());
    own_.position_km = departure.centre_km;
}

void MapTablet::toggle() {
    open_ = !open_;
    dragging_ = false;
    adding_ = false;
    placing_ = false;
    changed_ = true;
    shown_lines_.clear();
}

float MapTablet::capital_px(glm::uvec2 window_px) const {
    // Below the readout in the corner of the window, and on at most half of its width.
    const float below = 7.6F * hud_capital_px(window_px);
    return std::min((static_cast<float>(window_px.y) - below) / (kHeight + 1.0F),
                    0.5F * static_cast<float>(window_px.x) / kWidth);
}

MapTablet::Rectangle MapTablet::whole(glm::uvec2 window_px) const {
    const float capital = capital_px(window_px);
    const glm::vec2 size = glm::floor(glm::vec2(kWidth, kHeight) * capital);
    const glm::vec2 from =
        glm::floor(glm::vec2(hud_capital_px(window_px), static_cast<float>(window_px.y) - size.y - capital));
    return {from, from + size};
}

MapTablet::Rectangle MapTablet::screen(glm::uvec2 window_px) const {
    const float capital = capital_px(window_px);
    const Rectangle all = whole(window_px);
    return {glm::floor(all.from + glm::vec2(kBorder, kTabs) * capital),
            glm::floor(all.to - glm::vec2(kBorder, kReadout) * capital)};
}

std::vector<MapTablet::Placed> MapTablet::buttons(glm::uvec2 window_px) const {
    const float capital = capital_px(window_px);
    const Rectangle all = whole(window_px);
    std::vector<Placed> result;
    const auto add = [&](Button button, glm::vec2 from, glm::vec2 size) {
        result.push_back({button, {from, from + size * capital}});
    };
    const glm::vec2 tabs = all.from + glm::vec2(kBorder, 0.6F) * capital;
    constexpr float kTab = 9.4F;
    add(Button::kArea, tabs, {kTab, 2.1F});
    add(Button::kDiagram, tabs + glm::vec2((kTab + 0.4F) * capital, 0.0F), {kTab, 2.1F});
    add(Button::kData, tabs + glm::vec2(2.0F * (kTab + 0.4F) * capital, 0.0F), {kTab, 2.1F});
    add(Button::kClose, {all.to.x - (kBorder + 2.1F) * capital, tabs.y}, {2.1F, 2.1F});
    if (page_ != Page::kData) {
        const Rectangle chart = screen(window_px);
        const glm::vec2 corner(chart.to.x - 3.1F * capital, chart.from.y + 2.0F * capital);
        add(Button::kCloser, corner, {2.6F, 2.6F});
        add(Button::kFarther, corner + glm::vec2(0.0F, 3.0F * capital), {2.6F, 2.6F});
        add(Button::kOwnship, corner + glm::vec2(0.0F, 6.0F * capital), {2.6F, 2.6F});
    }
    if (page_ == Page::kArea) { // What to do with the chosen airfield, above the scale.
        const Rectangle chart = screen(window_px);
        glm::vec2 from(chart.from.x + 0.5F * capital, chart.to.y - 5.0F * capital);
        const auto in_row = [&](Button button, float width) {
            add(button, from, {width, 2.3F});
            from.x += (width + 0.4F) * capital;
        };
        if (is_destination()) {
            if (!ship_) {
                in_row(Button::kPattern, 7.6F);
                in_row(Button::kStraightIn, 9.4F);
            }
            in_row(Button::kClear, 9.0F);
        } else {
            in_row(Button::kFlyThere, 17.0F);
        }
        if (route_) { // The player's own points, in a row above.
            from = {chart.from.x + 0.5F * capital, from.y - 2.7F * capital};
            in_row(Button::kAddPoints, 9.4F);
            if (route_->arrival_begins > std::max(route_->own_begin, next_point_)) {
                in_row(Button::kRemovePoint, 9.4F);
            }
        }
    }
    return result;
}

ChartView MapTablet::view(glm::uvec2 window_px) const {
    const Rectangle chart = screen(window_px);
    const glm::uvec2 size(glm::max(chart.to - chart.from, glm::vec2(1.0F)));
    if (page_ == Page::kDiagram) {
        ChartView shown = diagram_view(airfield(), size);
        shown.centre_km += diagram_shift_km_;
        shown.km_per_px /= diagram_closer_;
        return shown;
    }
    return {centre_km_, width_km_ / size.x, size};
}

void MapTablet::zoom(double factor, const world::MapPositionKm& fixed) {
    if (page_ == Page::kDiagram) {
        const double closer = std::clamp(diagram_closer_ / factor, 1.0, kClosestDiagram);
        const world::MapPositionKm middle = diagram_view(airfield(), {1, 1}).centre_km;
        diagram_shift_km_ =
            (fixed + (middle + diagram_shift_km_ - fixed) * (diagram_closer_ / closer)) - middle;
        diagram_closer_ = closer;
        if (closer == 1.0) {
            diagram_shift_km_ = {};
        }
        changed_ = true;
        return;
    }
    const double width = std::clamp(width_km_ * factor, kNearestKm, kFarthestKm);
    centre_km_ = fixed + (centre_km_ - fixed) * (width / width_km_);
    changed_ = changed_ || width != width_km_;
    width_km_ = width;
}

void MapTablet::press(Button button) {
    changed_ = true;
    // The buttons keep the own aircraft or the middle in place.
    const world::MapPositionKm fixed = page_ == Page::kDiagram
                                           ? diagram_view(airfield(), {1, 1}).centre_km + diagram_shift_km_
                                       : follow_ ? own_.position_km
                                                 : centre_km_;
    switch (button) {
    case Button::kArea:
        page_ = Page::kArea;
        break;
    case Button::kDiagram:
        page_ = Page::kDiagram;
        break;
    case Button::kData:
        page_ = Page::kData;
        break;
    case Button::kClose:
        open_ = false;
        break;
    case Button::kCloser:
        zoom(0.5, fixed);
        break;
    case Button::kFarther:
        zoom(2.0, fixed);
        break;
    case Button::kOwnship:
        if (page_ == Page::kDiagram) {
            diagram_shift_km_ = {};
            diagram_closer_ = 1.0;
            break;
        }
        centre_km_ = own_.position_km;
        follow_ = true;
        break;
    case Button::kFlyThere:
        choice_ = ship_ ? DestinationChoice{.airfield = {}, .arrival = {}, .ship = true}
                        : DestinationChoice{.airfield = selected_, .arrival = {}};
        break;
    case Button::kPattern:
        choice_ = DestinationChoice{.airfield = selected_, .arrival = Arrival::kPattern};
        break;
    case Button::kStraightIn:
        choice_ = DestinationChoice{.airfield = selected_, .arrival = Arrival::kStraightIn};
        break;
    case Button::kClear:
        choice_ = DestinationChoice{};
        break;
    case Button::kAddPoints:
        adding_ = !adding_;
        break;
    case Button::kRemovePoint:
        point_choice_ = PointChoice{};
        break;
    }
}

const MapContact* MapTablet::ship_contact() const {
    const auto found = std::ranges::find_if(contacts_, &MapContact::ship);
    return found == contacts_.end() ? nullptr : &*found;
}

world::MapPositionKm MapTablet::chosen_km() const {
    const MapContact* const ship = ship_ ? ship_contact() : nullptr;
    return ship != nullptr ? ship->position_km : airfield().centre_km;
}

bool MapTablet::update(const input::InputState& input, glm::uvec2 window_px) {
    if (!open_) {
        return false;
    }
    if (input.pressed(input::Key::kM) && input.down(input::Key::kShift)) {
        press(page_ == Page::kArea      ? Button::kDiagram
              : page_ == Page::kDiagram ? Button::kData
                                        : Button::kArea);
    }
    if (relief_.work(kReliefBudget)) {
        changed_ = changed_ || page_ == Page::kArea;
    }
    const glm::vec2 pointer = input.pointer_px();
    const bool over = whole(window_px).contains(pointer);
    const Rectangle chart = screen(window_px);
    if (!input.orbit_button()) {
        dragging_ = false;
        if (std::exchange(placing_, false)) {
            point_choice_ = PointChoice{view(window_px).map_from_px(last_pointer_px_ - chart.from)};
        }
    }
    const glm::dvec2 moved = pointer - last_pointer_px_;
    last_pointer_px_ = pointer;
    if (input.clicked() && over) {
        dragging_ = true;
        dragged_px_ = 0.0F;
        const auto all = buttons(window_px);
        const auto hit =
            std::ranges::find_if(all, [&](const Placed& each) { return each.place.contains(pointer); });
        if (hit != all.end()) {
            press(hit->button);
        } else if (page_ == Page::kArea && chart.contains(pointer)) {
            const ChartView shown = view(window_px);
            const auto near_px = [&](const world::MapPositionKm& position) {
                return glm::distance(shown.px_from_map(position), glm::dvec2(pointer - chart.from));
            };
            const MapContact* const ship = ship_offered_ ? ship_contact() : nullptr;
            if (adding_) {
                placing_ = true;
            } else if (ship != nullptr && near_px(ship->position_km) < 1.6 * capital_px(window_px)) {
                ship_ = true;
                changed_ = true;
            } else if (const auto found = airfield_at(view(window_px), world_->airfields(),
                                                      pointer - chart.from, 1.6 * capital_px(window_px))) {
                selected_ = *found;
                ship_ = false;
                diagram_shift_km_ = {};
                diagram_closer_ = 1.0;
                changed_ = true;
            }
        }
        return true;
    }
    if (page_ != Page::kData && over && input.wheel() != 0.0F) {
        zoom(std::pow(0.8, input.wheel()), view(window_px).map_from_px(pointer - chart.from));
        follow_ = follow_ && page_ != Page::kArea;
    }
    if (dragging_ && page_ != Page::kData) {
        // The first pixels may be a shaky click.
        dragged_px_ += glm::length(input.mouse_motion());
        placing_ = placing_ && dragged_px_ <= 4.0F;
        if (dragged_px_ > 4.0F && input.mouse_motion() != glm::vec2(0.0F)) {
            // The motion comes in points of the window, which may be several pixels, so take the pointer's.
            const glm::dvec2 way = moved * view(window_px).km_per_px;
            if (page_ == Page::kArea) {
                centre_km_ -= way;
                follow_ = false;
            } else if (diagram_closer_ > 1.0) {
                diagram_shift_km_ -= way;
            }
            changed_ = true;
        }
    }
    return over || dragging_;
}

void MapTablet::show(const Ownship& own, std::vector<MapContact> contacts) {
    own_ = own;
    contacts_ = std::move(contacts);
    // Before it leaves the middle half of the chart, which is higher than wide.
    if (open_ && follow_) {
        const glm::dvec2 off = glm::abs(own_.position_km - centre_km_);
        if (std::max(off.x, off.y) > 0.25 * width_km_) {
            centre_km_ = own_.position_km;
            changed_ = changed_ || page_ == Page::kArea;
        }
    }
}

void MapTablet::show_route(const RouteFollower* route) {
    if (route == nullptr) {
        changed_ = changed_ || route_;
        route_.reset();
        adding_ = false;
        next_point_ = 0;
        return;
    }
    if (route_ != route->route() || next_point_ != route->next()) {
        route_ = route->route();
        next_point_ = route->next();
        changed_ = true;
    }
}

std::optional<MapTablet::Part> MapTablet::chart(glm::uvec2 window_px) {
    if (!changed_ && window_px == drawn_for_px_) {
        return std::nullopt;
    }
    changed_ = false;
    drawn_for_px_ = window_px;
    const float capital = capital_px(window_px);
    const Rectangle all = whole(window_px);
    const Rectangle place = screen(window_px);
    TextCanvas canvas(glm::uvec2(all.to - all.from));
    canvas.fill({0.0F, 0.0F}, all.to - all.from, kRule);
    canvas.fill(glm::vec2(0.15F * capital), all.to - all.from - 0.15F * capital, kCase);
    const ChartView shown = view(window_px);
    switch (page_) {
    case Page::kArea:
        relief_.request(shown);
        canvas.copy(area_chart(relief_, shown, world_->airfields(), selected_, 0.95F * capital, std::nullopt,
                               {route_ ? &*route_ : nullptr, next_point_}),
                    glm::ivec2(place.from - all.from));
        break;
    case Page::kDiagram:
        canvas.copy(airfield_diagram(airfield(), shown, 0.95F * capital), glm::ivec2(place.from - all.from));
        break;
    case Page::kData:
        canvas.copy(data_page(shown.size_px, capital), glm::ivec2(place.from - all.from));
        break;
    }
    for (const auto& [button, at] : buttons(window_px)) {
        std::string name;
        bool active = false;
        switch (button) {
        case Button::kArea:
            name = "AREA";
            active = page_ == Page::kArea;
            break;
        case Button::kDiagram:
            name = "ARPT DIAG";
            active = page_ == Page::kDiagram;
            break;
        case Button::kData:
            name = "AFLD DATA";
            active = page_ == Page::kData;
            break;
        case Button::kClose:
            name = "X";
            break;
        case Button::kCloser:
            name = "+";
            break;
        case Button::kFarther:
            name = "-";
            break;
        case Button::kOwnship:
            name = page_ == Page::kArea ? "OWN" : "ALL";
            active = page_ == Page::kArea ? follow_ : diagram_closer_ == 1.0;
            break;
        case Button::kFlyThere:
            name = std::format("SET DEST {}", chosen());
            break;
        case Button::kPattern:
            name = "PATTERN";
            active = route_ && route_->arrival == Arrival::kPattern;
            break;
        case Button::kStraightIn:
            name = "STRAIGHT IN";
            active = route_ && route_->arrival == Arrival::kStraightIn;
            break;
        case Button::kClear:
            name = "CLEAR DEST";
            break;
        case Button::kAddPoints:
            name = "ADD POINTS";
            active = adding_;
            break;
        case Button::kRemovePoint:
            name = "DEL POINT";
            break;
        }
        canvas.fill(at.from - all.from, at.to - all.from, active ? kText : kField);
        const float text = (name.size() == 1 ? 1.1F : 0.85F) * capital;
        const glm::vec2 size(print_width_px(name, text), text);
        canvas.print((at.from + at.to - size) / 2.0F - all.from, text, name, active ? kInk : kText);
    }
    return Part{canvas.image(), glm::ivec2(all.from)};
}

core::Image MapTablet::data_page(glm::uvec2 size_px, float capital) const {
    const world::Airfield& field = airfield();
    TextCanvas canvas(size_px);
    canvas.fill({0.0F, 0.0F}, glm::vec2(size_px), {0.05F, 0.06F, 0.07F, 1.0F});
    const float left = 0.9F * capital;
    float top = 1.0F * capital;
    const auto line = [&](std::string_view text, const TextColor& color, float size = 0.85F) {
        canvas.print({left, top}, size * capital, slashed(text), color);
        top += 1.85F * size * capital;
    };
    const auto row = [&](std::string_view name, std::string_view text) {
        canvas.print({left, top}, 0.8F * capital, name, kQuiet);
        canvas.print({left + 7.6F * capital, top}, 0.8F * capital, slashed(text), kText);
        top += 1.65F * capital;
    };
    std::string name = field.name;
    std::ranges::transform(name, name.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    line(name, kText, 1.05F);
    line(std::format("{}   {}", field.ident, name_of(side_of(field))), kText, 0.95F);
    top += 0.4F * capital;
    const long heading = whole_degrees(field.heading_rad);
    const long opposite = heading > 180 ? heading - 180 : heading + 180;
    const auto buildings = world::airport_buildings(field);
    const auto hangars =
        std::ranges::count(buildings, world::Building::Kind::kHangar, &world::Building::kind);
    row("PSN", position_text(field.centre_km));
    row("ELEV", std::format("{} FT MSL", std::lround(field.elevation_m * kFeetPerMetre)));
    row("RWY", std::format("{}/{}   {} X {} FT", world::runway_designator(field),
                           world::runway_designator(field, true), std::lround(field.length_m * kFeetPerMetre),
                           std::lround(field.runway_width_m() * kFeetPerMetre)));
    row("RWY HDG", std::format("{:03}T/{:03}T", heading, opposite));
    row("SFC", "PAVED");
    row("LGT", field.length_m > world::kCentrelineLightsFromM ? "THR, EDGE, CL, TWY" : "THR, EDGE, TWY");
    row("PAPI", "3.0 DEG, BOTH ENDS");
    row("PRKG", std::format("{} STANDS, {} OF RWY {}", field.stands, field.apron_side > 0 ? "RIGHT" : "LEFT",
                            world::runway_designator(field)));
    row("HANGARS", std::format("{}", hangars));
    row("TWR", "ON CALL, KEY T");
    top += 0.5F * capital;
    line("NEAREST AIRFIELDS", kText, 0.9F);
    std::vector<std::pair<double, const world::Airfield*>> others;
    others.reserve(world_->airfields().size());
    for (const auto& other : world_->airfields()) {
        if (other.ident != field.ident) {
            others.emplace_back(bearing_range(field.centre_km, other.centre_km).range_nm, &other);
        }
    }
    std::ranges::sort(others, {}, [](const auto& each) { return each.first; });
    for (std::size_t i = 0; i < std::min<std::size_t>(others.size(), 5); ++i) {
        const world::Airfield& other = *others[i].second;
        const auto way = bearing_range(field.centre_km, other.centre_km);
        TextColor color = kText;
        if (side_of(other) == Side::kRed) {
            color = {1.0F, 0.55F, 0.52F, 1.0F};
        }
        canvas.print({left, top}, 0.8F * capital,
                     slashed(std::format("{}  {:03.0f}T/{:.0f} NM", other.ident, std::round(way.bearing_deg),
                                         way.range_nm)),
                     color);
        canvas.print({left + 18.5F * capital, top}, 0.8F * capital,
                     slashed(std::format("RWY {} FT", std::lround(other.length_m * kFeetPerMetre))), color);
        top += 1.65F * capital;
    }
    top += 0.5F * capital;
    line("RMK: ALL DIRECTIONS TRUE. NO NAVAIDS.", kQuiet, 0.7F);
    line("NOT FOR REAL-WORLD NAVIGATION", kQuiet, 0.7F);
    return canvas.image();
}

std::vector<std::string> MapTablet::readout_lines() const {
    const auto way = bearing_range(own_.position_km, chosen_km());
    std::string time = "--+--";
    if (own_.ground_speed_kt > 40.0) {
        const long minutes = std::lround(way.range_nm / own_.ground_speed_kt * 60.0);
        time = std::format("{:02}+{:02}", minutes / 60, minutes % 60);
    }
    // To the next point of the route there, else straight to it.
    std::string next(chosen());
    auto next_way = way;
    if (route_ && is_destination() && next_point_ < route_->points.size()) {
        const RoutePoint& point = route_->points[next_point_];
        next += std::format(" {}", point.name);
        next_way = bearing_range(own_.position_km, point.position_km);
    }
    std::vector<std::string> lines{
        std::format("OWN  {}", position_text(own_.position_km)),
        std::format("HDG {:03}T  GS {}  ALT {}", whole_degrees(own_.heading_rad),
                    std::lround(own_.ground_speed_kt), std::lround(own_.altitude_ft / 10.0) * 10),
        std::format("{}  BRG {:03}T  RNG {:.1f} NM", next, whole_degrees(glm::radians(next_way.bearing_deg)),
                    next_way.range_nm),
        std::format("ETE {}  FUEL {} LB", time, std::lround(own_.fuel_lb / 100.0) * 100)};
    std::ranges::transform(lines, lines.begin(), [](const std::string& line) { return slashed(line); });
    return lines;
}

std::optional<MapTablet::Part> MapTablet::readout(glm::uvec2 window_px) {
    std::vector<std::string> lines = readout_lines();
    if (lines == shown_lines_ && window_px == readout_for_px_) {
        return std::nullopt;
    }
    shown_lines_ = std::move(lines);
    readout_for_px_ = window_px;
    const float capital = capital_px(window_px);
    const Rectangle all = whole(window_px);
    const glm::vec2 from =
        glm::floor(glm::vec2(all.from.x + kBorder * capital, all.to.y - (kReadout - 0.3F) * capital));
    const glm::vec2 to = glm::floor(all.to - kBorder * capital);
    TextCanvas canvas(glm::uvec2(to - from));
    canvas.fill({0.0F, 0.0F}, to - from, {0.03F, 0.05F, 0.04F, 1.0F});
    float top = 0.45F * capital;
    for (const std::string& line : shown_lines_) {
        canvas.print({0.6F * capital, top}, 0.85F * capital, line, kGo);
        top += 1.5F * capital;
    }
    return Part{canvas.image(), glm::ivec2(from)};
}

std::vector<MapTablet::Part> MapTablet::symbols(glm::uvec2 window_px) const {
    std::vector<Part> parts;
    if (page_ == Page::kData) {
        return parts;
    }
    const float capital = capital_px(window_px);
    const Rectangle place = screen(window_px);
    const ChartView shown = view(window_px);
    const auto add = [&](const world::MapPositionKm& position, core::Image image, glm::ivec2 anchor) {
        const glm::vec2 at = place.from + glm::vec2(shown.px_from_map(position));
        if (place.contains(at)) {
            parts.push_back({std::move(image), glm::ivec2(at) - anchor});
        }
    };
    core::Image own = ownship_image(own_.heading_rad, capital);
    const glm::ivec2 middle(static_cast<int>(own.width) / 2);
    add(own_.position_km, std::move(own), middle);
    for (const MapContact& contact : contacts_) {
        glm::ivec2 anchor{0};
        core::Image image = contact_image(contact, capital, anchor);
        add(contact.position_km, std::move(image), anchor);
    }
    return parts;
}

} // namespace circuit::game
