#include "game/chart.h"

#include "engine/core/stroke_font.h"
#include "world/airport_buildings.h"
#include "world/airport_layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>
#include <numbers>

namespace circuit::game {
namespace {

constexpr double kKmPerNauticalMile = 1.852;
constexpr double kFeetPerMetre = 1.0 / 0.3048;
constexpr TextColor kInk{0.10F, 0.12F, 0.16F, 1.0F};
constexpr TextColor kLabelPaper{0.96F, 0.96F, 0.92F, 0.72F};
constexpr glm::vec3 kSea{0.56F, 0.71F, 0.80F};

struct Tint {
    double height_ft;
    glm::vec3 color;
};
/// The tints of aeronautical charts: green lowland, then buff to brown.
constexpr std::array<Tint, 6> kTints{{{0.0, {0.72F, 0.79F, 0.62F}},
                                      {1000.0, {0.86F, 0.85F, 0.66F}},
                                      {2000.0, {0.87F, 0.78F, 0.56F}},
                                      {3500.0, {0.80F, 0.66F, 0.45F}},
                                      {5000.0, {0.69F, 0.53F, 0.36F}},
                                      {8000.0, {0.58F, 0.43F, 0.31F}}}};

glm::vec3 tint(const world::TerrainSample& sample) {
    if (sample.water) {
        return kSea;
    }
    const double height_ft = sample.height_m * kFeetPerMetre;
    glm::vec3 color = kTints.back().color;
    for (std::size_t i = 1; i < kTints.size(); ++i) {
        if (height_ft < kTints[i].height_ft) {
            const double part =
                (height_ft - kTints[i - 1].height_ft) / (kTints[i].height_ft - kTints[i - 1].height_ft);
            color = glm::mix(kTints[i - 1].color, kTints[i].color, static_cast<float>(std::max(part, 0.0)));
            break;
        }
    }
    color = glm::mix(color, glm::vec3(0.90F, 0.82F, 0.62F), 0.6F * static_cast<float>(sample.desert));
    return glm::mix(color, glm::vec3(0.50F, 0.64F, 0.43F), 0.45F * static_cast<float>(sample.forest));
}

/// Writes centred, on a light ground so that it can be read on any tint.
void label(TextCanvas& canvas, glm::vec2 middle, float capital, std::string_view text,
           const TextColor& color) {
    const float width = print_width_px(text, capital);
    const glm::vec2 from = middle - glm::vec2(width, capital) / 2.0F;
    canvas.fill(from - capital * 0.3F, from + glm::vec2(width, capital) + capital * 0.3F, kLabelPaper);
    canvas.print(from, capital, text, color);
}

glm::vec2 direction(double heading_rad) {
    return {static_cast<float>(std::sin(heading_rad)), static_cast<float>(-std::cos(heading_rad))};
}

void north_arrow(TextCanvas& canvas, glm::vec2 foot, float capital) {
    canvas.line(foot, foot - glm::vec2(0.0F, 2.4F * capital), 0.14F * capital, kInk);
    canvas.line(foot - glm::vec2(0.0F, 2.4F * capital), foot + glm::vec2(-0.45F, -1.5F) * capital,
                0.14F * capital, kInk);
    canvas.line(foot - glm::vec2(0.0F, 2.4F * capital), foot + glm::vec2(0.45F, -1.5F) * capital,
                0.14F * capital, kInk);
    label(canvas, foot + glm::vec2(0.0F, -3.4F * capital), 0.9F * capital, "TN", kInk);
}

/// The longest round length that fits.
double round_length(double longest) {
    const double power = std::pow(10.0, std::floor(std::log10(longest)));
    for (const double step : {5.0, 2.0}) {
        if (step * power <= longest) {
            return step * power;
        }
    }
    return power;
}

void scale_bar(TextCanvas& canvas, glm::vec2 left, float capital, double px_per_unit, std::string_view unit) {
    const double length = round_length(12.0 * capital / px_per_unit);
    const auto width = static_cast<float>(length * px_per_unit);
    canvas.fill(left - glm::vec2(0.5F, 1.7F) * capital,
                left + glm::vec2(width + 0.5F * capital, 0.5F * capital), kLabelPaper);
    canvas.line(left, left + glm::vec2(width, 0.0F), 0.16F * capital, kInk);
    for (const float x : {0.0F, width / 2.0F, width}) {
        canvas.line(left + glm::vec2(x, 0.0F), left + glm::vec2(x, -0.4F * capital), 0.12F * capital, kInk);
    }
    canvas.print(left - glm::vec2(0.0F, 1.4F * capital), 0.75F * capital,
                 slashed(std::format("{:g} {}", length, unit)), kInk);
}

/// Lines of latitude and longitude with their names at the edges.
void graticule(TextCanvas& canvas, const ChartView& view, float capital) {
    constexpr TextColor kLine{0.20F, 0.27F, 0.38F, 0.35F};
    const glm::dvec2 size(view.size_px);
    const auto north_west = world::geodetic_from_map(view.map_from_px({0.0, 0.0}), 0.0);
    const auto south_east = world::geodetic_from_map(view.map_from_px(size), 0.0);
    const double px_per_minute = kKmPerNauticalMile / view.km_per_px;
    double step_min = 120.0;
    for (const double candidate : {60.0, 30.0, 10.0, 5.0, 2.0, 1.0}) {
        if (candidate * px_per_minute >= 9.0 * capital) {
            step_min = candidate;
        }
    }
    const auto name = [](double minutes, char positive, char negative, int digits) {
        const long whole = std::lround(std::abs(minutes));
        return slashed(std::format("{}{:0{}} {:02}", minutes < -0.5 ? negative : positive, whole / 60, digits,
                                   whole % 60));
    };
    const auto minutes = [](double angle_rad) { return glm::degrees(angle_rad) * 60.0; };
    const int first_column = static_cast<int>(std::ceil(minutes(north_west.longitude_rad) / step_min));
    const int last_column = static_cast<int>(std::floor(minutes(south_east.longitude_rad) / step_min));
    for (int i = first_column; i <= last_column; ++i) {
        const double longitude_min = i * step_min;
        const double x =
            view.px_from_map(world::map_from_geodetic({0.0, glm::radians(longitude_min / 60.0), 0.0})).x;
        canvas.line({x, 0.0}, {x, size.y}, 0.10F * capital, kLine);
        label(canvas, {x, 1.0F * capital}, 0.65F * capital, name(longitude_min, 'E', 'W', 3), kInk);
    }
    const int first_row = static_cast<int>(std::ceil(minutes(south_east.latitude_rad) / step_min));
    const int last_row = static_cast<int>(std::floor(minutes(north_west.latitude_rad) / step_min));
    for (int i = first_row; i <= last_row; ++i) {
        const double latitude_min = i * step_min;
        const double y =
            view.px_from_map(world::map_from_geodetic({glm::radians(latitude_min / 60.0), 0.0, 0.0})).y;
        canvas.line({0.0, y}, {size.x, y}, 0.10F * capital, kLine);
        const std::string text = name(latitude_min, 'N', 'S', 2);
        label(canvas, {print_width_px(text, 0.65F * capital) / 2.0F + 0.4F * capital, y}, 0.65F * capital,
              text, kInk);
    }
}

/// Magenta, as courses are on aeronautical charts. What is flown already is thin.
void route_line(TextCanvas& canvas, const ChartView& view, const Route& route, std::size_t next,
                float capital) {
    constexpr TextColor kCourse{0.72F, 0.02F, 0.52F, 1.0F};
    glm::vec2 from(view.px_from_map(route.from_km));
    for (std::size_t i = 0; i < route.points.size(); ++i) {
        const glm::vec2 to(view.px_from_map(route.points[i].position_km));
        const float width = (i < next ? 0.12F : 0.26F) * capital;
        canvas.line(from, to, width + 0.2F * capital, {1.0F, 1.0F, 1.0F, 0.75F});
        canvas.line(from, to, width, kCourse);
        from = to;
    }
    std::vector<glm::vec2> named;
    for (std::size_t i = 0; i < route.points.size(); ++i) {
        const glm::vec2 at(view.px_from_map(route.points[i].position_km));
        canvas.disc(at, 0.34F * capital, {1.0F, 1.0F, 1.0F, 1.0F});
        canvas.circle(at, 0.34F * capital, 0.16F * capital, kCourse);
        const bool crowded = std::ranges::any_of(named, [&](const glm::vec2& other) {
            return std::abs(other.x - at.x) < 6.0F * capital && std::abs(other.y - at.y) < 1.5F * capital;
        });
        // The airfield has its own name there.
        if (!crowded && i + 1 < route.points.size()) {
            named.push_back(at);
            label(canvas, at - glm::vec2(0.0F, 1.3F * capital), 0.7F * capital, route.points[i].name,
                  kCourse);
        }
    }
}

} // namespace

Side side_of(const world::Airfield& airfield) {
    return airfield.ident.starts_with('B')   ? Side::kBlue
           : airfield.ident.starts_with('R') ? Side::kRed
                                             : Side::kNeutral;
}

std::string_view name_of(Side side) {
    switch (side) {
    case Side::kBlue:
        return "BLUE FORCE";
    case Side::kRed:
        return "RED FORCE";
    case Side::kNeutral:
        break;
    }
    return "NEUTRAL";
}

TextColor chart_color(Side side) {
    switch (side) {
    case Side::kBlue:
        return {0.03F, 0.22F, 0.62F, 1.0F};
    case Side::kRed:
        return {0.72F, 0.05F, 0.09F, 1.0F};
    case Side::kNeutral:
        break;
    }
    return {0.02F, 0.38F, 0.16F, 1.0F};
}

std::string slashed(std::string_view text) {
    std::string result(text);
    std::ranges::replace(result, '0', core::kSlashedZero);
    return result;
}

std::string position_text(const world::MapPositionKm& position) {
    const auto geodetic = world::geodetic_from_map(position, 0.0);
    const auto angle = [](double rad, char positive, char negative, int digits) {
        const long hundredths = std::lround(std::abs(glm::degrees(rad)) * 6000.0);
        return std::format("{}{:0{}} {:05.2f}", rad < 0.0 && hundredths > 0 ? negative : positive,
                           hundredths / 6000, digits, static_cast<double>(hundredths % 6000) / 100.0);
    };
    return angle(geodetic.latitude_rad, 'N', 'S', 2) + " " + angle(geodetic.longitude_rad, 'E', 'W', 3);
}

glm::dvec2 ChartView::px_from_map(const world::MapPositionKm& position) const {
    return (position - centre_km) / km_per_px + glm::dvec2(size_px) / 2.0;
}

world::MapPositionKm ChartView::map_from_px(const glm::dvec2& px) const {
    return centre_km + (px - glm::dvec2(size_px) / 2.0) * km_per_px;
}

BearingRange bearing_range(const world::MapPositionKm& from, const world::MapPositionKm& to) {
    // The map is 1,000 km wide on the equator, where a straight line on it is a great circle within a
    // fraction of a degree.
    const glm::dvec2 way = to - from;
    double bearing = glm::degrees(std::atan2(way.x, -way.y));
    if (bearing <= 0.0) {
        bearing += 360.0;
    }
    return {bearing, glm::length(way) / kKmPerNauticalMile};
}

ReliefPicture::ReliefPicture(const world::TerrainFunction& world) : world_(&world) {
    constexpr double kCoarseKm = 8.0;
    whole_.km_per_cell = kCoarseKm;
    whole_.columns = static_cast<int>(world::kMapSizeKm.x / kCoarseKm) + 1;
    whole_.rows = static_cast<int>(world::kMapSizeKm.y / kCoarseKm) + 1;
    for (int row = 0; row < whole_.rows; ++row) {
        add_row(whole_);
    }
    paint(whole_);
}

void ReliefPicture::add_row(Raster& raster) const {
    const auto columns = static_cast<std::size_t>(raster.columns);
    const std::size_t row = raster.samples.size() / columns;
    raster.samples.reserve(columns * static_cast<std::size_t>(raster.rows));
    for (int column = 0; column < raster.columns; ++column) {
        raster.samples.push_back(
            world_->at(raster.north_west_km + glm::dvec2(column, row) * raster.km_per_cell));
    }
}

void ReliefPicture::paint(Raster& raster) {
    raster.colors.reserve(raster.samples.size());
    const auto height = [&raster](int column, int row) {
        const int x = std::clamp(column, 0, raster.columns - 1);
        const int y = std::clamp(row, 0, raster.rows - 1);
        return raster
            .samples[static_cast<std::size_t>(y) * static_cast<std::size_t>(raster.columns) +
                     static_cast<std::size_t>(x)]
            .height_m;
    };
    for (int row = 0; row < raster.rows; ++row) {
        for (int column = 0; column < raster.columns; ++column) {
            const auto& sample = raster.samples[raster.colors.size()];
            glm::vec3 color = tint(sample);
            if (!sample.water) {
                // Light from the north-west: slopes that face it are bright. 1 in 8 is as dark as it gets.
                const double rise = (height(column + 1, row + 1) - height(column - 1, row - 1)) /
                                    (2.0 * std::numbers::sqrt2 * raster.km_per_cell * 1000.0);
                color *= static_cast<float>(1.0 + std::clamp(rise * 8.0, -1.0, 1.0) * 0.28);
            }
            raster.colors.push_back(glm::clamp(color, 0.0F, 1.0F));
        }
    }
}

void ReliefPicture::request(const ChartView& view) {
    if (view.centre_km == requested_.centre_km && view.km_per_px == requested_.km_per_px &&
        view.size_px == requested_.size_px) {
        return;
    }
    requested_ = view;
    Raster raster;
    raster.km_per_cell = 2.0 * view.km_per_px;
    raster.north_west_km = view.map_from_px({0.0, 0.0});
    raster.columns = static_cast<int>(view.size_px.x) / 2 + 2;
    raster.rows = static_cast<int>(view.size_px.y) / 2 + 2;
    pending_ = std::move(raster);
}

bool ReliefPicture::work(std::chrono::microseconds budget) {
    if (!pending_) {
        return false;
    }
    const auto until = std::chrono::steady_clock::now() + budget;
    const std::size_t all =
        static_cast<std::size_t>(pending_->columns) * static_cast<std::size_t>(pending_->rows);
    do {
        if (pending_->samples.size() == all) {
            paint(*pending_);
            fine_ = std::move(*pending_);
            pending_.reset();
            return true;
        }
        add_row(*pending_);
    } while (std::chrono::steady_clock::now() < until);
    return false;
}

std::optional<glm::vec3> ReliefPicture::color_in(const Raster& raster, const world::MapPositionKm& position) {
    const glm::dvec2 cell = (position - raster.north_west_km) / raster.km_per_cell;
    if (raster.colors.empty() ||
        !(cell.x >= 0.0 && cell.y >= 0.0 && cell.x < raster.columns - 1 && cell.y < raster.rows - 1)) {
        return std::nullopt;
    }
    const auto column = static_cast<std::size_t>(cell.x);
    const auto row = static_cast<std::size_t>(cell.y);
    const std::size_t at = row * static_cast<std::size_t>(raster.columns) + column;
    const auto below = static_cast<std::size_t>(raster.columns);
    const glm::vec2 part(glm::fract(cell));
    return glm::mix(glm::mix(raster.colors[at], raster.colors[at + 1], part.x),
                    glm::mix(raster.colors[at + below], raster.colors[at + below + 1], part.x), part.y);
}

TextColor ReliefPicture::color_at(const world::MapPositionKm& position) const {
    const auto fine = color_in(fine_, position);
    const glm::vec3 color = fine ? *fine : color_in(whole_, position).value_or(kSea);
    return {color.r, color.g, color.b, 1.0F};
}

core::Image area_chart(const ReliefPicture& relief, const ChartView& view,
                       const std::vector<world::Airfield>& airfields, std::size_t selected, float capital_px,
                       const std::optional<ShipMark>& ship, const RouteMark& marked) {
    TextCanvas canvas(view.size_px);
    canvas.paint([&](glm::vec2 px) { return relief.color_at(view.map_from_px(px)); });
    graticule(canvas, view, capital_px);
    // A circle with the direction of the runway; military fields have a second one, as in ICAO Annex 4.
    const float radius = 0.62F * capital_px;
    const float stroke = 0.15F * capital_px;
    // The chosen one gets its name first, the others where there is still room.
    const float below = radius + 1.05F * capital_px;
    std::vector<bool> named(airfields.size(), false);
    const auto crowded = [&](std::size_t i) {
        const glm::vec2 at(view.px_from_map(airfields[i].centre_km));
        for (std::size_t j = 0; j < airfields.size(); ++j) {
            const glm::vec2 other = glm::vec2(view.px_from_map(airfields[j].centre_km)) - at;
            const glm::vec2 off = glm::abs(other - glm::vec2(0.0F, below));
            if (j != i && ((off.x < 2.4F * capital_px && off.y < 1.4F * capital_px) ||
                           (named[j] && std::abs(other.x) < 3.6F * capital_px &&
                            std::abs(other.y) < 1.5F * capital_px))) {
                return true;
            }
        }
        return false;
    };
    named.at(selected) = true;
    for (std::size_t i = 0; i < airfields.size(); ++i) {
        named[i] = named[i] || !crowded(i);
    }
    // The chosen one last, so that its label is on top.
    for (std::size_t n = 0; n < airfields.size(); ++n) {
        const std::size_t i = n + 1 == airfields.size() ? selected : n < selected ? n : n + 1;
        const world::Airfield& airfield = airfields.at(i);
        const glm::vec2 at(view.px_from_map(airfield.centre_km));
        const glm::vec2 size(view.size_px);
        const float margin = 3.0F * capital_px;
        if (at.x < -margin || at.y < -margin || at.x > size.x + margin || at.y > size.y + margin) {
            continue;
        }
        const Side side = side_of(airfield);
        const TextColor color = chart_color(side);
        if (i == selected) {
            canvas.circle(at, 1.55F * radius, 1.2F * stroke, {0.80F, 0.05F, 0.60F, 1.0F});
        }
        canvas.disc(at, radius, {0.97F, 0.97F, 0.94F, 0.9F});
        canvas.circle(at, radius, stroke, color);
        if (airfield.name.find("Base") != std::string::npos ||
            airfield.name.find("Naval") != std::string::npos) {
            canvas.circle(at, 0.58F * radius, stroke, color);
        }
        const glm::vec2 along = direction(airfield.heading_rad) * radius * 1.35F;
        canvas.line(at - along, at + along, 1.4F * stroke, color);
        if (named[i]) {
            label(canvas, at + glm::vec2(0.0F, below), 0.8F * capital_px, airfield.ident, color);
        }
    }
    if (ship) {
        // A circle with a line ahead, as on the map in flight.
        const glm::vec2 at(view.px_from_map(ship->position_km));
        const TextColor color = chart_color(Side::kBlue);
        if (ship->selected) {
            canvas.circle(at, 1.55F * radius, 1.2F * stroke, {0.80F, 0.05F, 0.60F, 1.0F});
        }
        canvas.disc(at, radius, {0.97F, 0.97F, 0.94F, 0.9F});
        canvas.circle(at, radius, stroke, color);
        canvas.line(at, at + direction(ship->course_rad) * radius * 2.2F, 1.4F * stroke, color);
        label(canvas, at + glm::vec2(0.0F, below), 0.8F * capital_px, "CVN", color);
    }
    if (marked.route != nullptr) {
        route_line(canvas, view, *marked.route, marked.next, capital_px);
    }
    const glm::vec2 corner(view.size_px);
    scale_bar(canvas, {1.0F * capital_px, corner.y - 1.0F * capital_px}, capital_px,
              kKmPerNauticalMile / view.km_per_px, "NM");
    north_arrow(canvas, {corner.x - 1.5F * capital_px, corner.y - 1.0F * capital_px}, capital_px);
    return canvas.image();
}

std::optional<std::size_t> airfield_at(const ChartView& view, const std::vector<world::Airfield>& airfields,
                                       const glm::dvec2& px, double reach_px) {
    std::optional<std::size_t> found;
    double nearest = reach_px;
    for (std::size_t i = 0; i < airfields.size(); ++i) {
        const double distance = glm::distance(view.px_from_map(airfields[i].centre_km), px);
        if (distance <= nearest) {
            nearest = distance;
            found = i;
        }
    }
    return found;
}

ChartView diagram_view(const world::Airfield& airfield, glm::uvec2 size_px) {
    glm::dvec2 low(1e9);
    glm::dvec2 high(-1e9);
    const auto include = [&](const world::FieldPositionM& from, const world::FieldPositionM& to) {
        for (const auto& corner :
             {from, to, world::FieldPositionM(from.x, to.y), world::FieldPositionM(to.x, from.y)}) {
            const auto place = world::map_from_field(airfield, corner);
            low = glm::min(low, place);
            high = glm::max(high, place);
        }
    };
    for (const auto& pavement : world::airport_layout(airfield).pavements) {
        include(pavement.from_m, pavement.to_m);
    }
    for (const auto& building : world::airport_buildings(airfield)) {
        include(building.from_m, building.to_m);
    }
    const glm::dvec2 needed = (high - low) / (glm::dvec2(size_px) * 0.84);
    return {(low + high) / 2.0, std::max(needed.x, needed.y), size_px};
}

core::Image airfield_diagram(const world::Airfield& airfield, const ChartView& view, float capital_px) {
    constexpr TextColor kPaper{0.93F, 0.93F, 0.89F, 1.0F};
    constexpr TextColor kTaxiway{0.70F, 0.71F, 0.71F, 1.0F};
    constexpr TextColor kApron{0.79F, 0.80F, 0.79F, 1.0F};
    constexpr TextColor kRunway{0.10F, 0.10F, 0.12F, 1.0F};
    constexpr TextColor kBuilding{0.36F, 0.40F, 0.46F, 1.0F};
    constexpr TextColor kTaxiLine{0.55F, 0.42F, 0.02F, 1.0F};
    TextCanvas canvas(view.size_px);
    canvas.fill({0.0F, 0.0F}, glm::vec2(view.size_px), kPaper);
    graticule(canvas, view, capital_px);
    const auto place = [&](const world::FieldPositionM& position) {
        return glm::vec2(view.px_from_map(world::map_from_field(airfield, position)));
    };
    const auto area = [&](const world::FieldPositionM& from, const world::FieldPositionM& to,
                          const TextColor& color) {
        canvas.polygon(std::array{place(from), place({to.x, from.y}), place(to), place({from.x, to.y})},
                       color);
    };
    const world::AirportLayout layout = world::airport_layout(airfield);
    for (const auto kind :
         {world::Pavement::Kind::kApron, world::Pavement::Kind::kTaxiway, world::Pavement::Kind::kRunway}) {
        for (const auto& pavement : layout.pavements) {
            if (pavement.kind == kind) {
                area(pavement.from_m, pavement.to_m,
                     kind == world::Pavement::Kind::kRunway    ? kRunway
                     : kind == world::Pavement::Kind::kTaxiway ? kTaxiway
                                                               : kApron);
            }
        }
    }
    const float thin = std::max(0.07F * capital_px, 1.0F);
    for (const auto& edge : layout.edges) {
        const auto& from = layout.nodes.at(static_cast<std::size_t>(edge.from));
        const auto& to = layout.nodes.at(static_cast<std::size_t>(edge.to));
        canvas.line(place(from.position_m), place(to.position_m), thin, kTaxiLine);
    }
    for (const auto& node : layout.nodes) {
        if (node.kind == world::TaxiNode::Kind::kHold) {
            constexpr double kHalf = 20.0;
            canvas.line(place(node.position_m - glm::dvec2(0.0, kHalf)),
                        place(node.position_m + glm::dvec2(0.0, kHalf)), 0.22F * capital_px,
                        {0.78F, 0.10F, 0.10F, 1.0F});
        }
    }
    const std::vector<world::Building> buildings = world::airport_buildings(airfield);
    const float small = 0.65F * capital_px;
    int hangar = 0;
    for (const auto& building : buildings) {
        area(building.from_m, building.to_m, kBuilding);
        const glm::vec2 middle = place((building.from_m + building.to_m) / 2.0);
        // Numbers where they fit, and the tower on the far side of the hangars' names.
        const bool tower = building.kind == world::Building::Kind::kTower;
        const float width =
            glm::distance(place(building.from_m), place({building.from_m.x, building.to_m.y}));
        if (tower) {
            label(canvas, middle + direction(airfield.heading_rad) * 2.4F * capital_px, small, "TWR", kInk);
        } else if (building.kind != world::Building::Kind::kHangar) {
            if (building.kind != world::Building::Kind::kShed && width > 3.F * capital_px)
                label(canvas, middle, small, building.kind == world::Building::Kind::kWorkshop ? "MX" : "OPS",
                      kInk);
        } else if (++hangar; width > 2.0F * capital_px) {
            label(canvas, middle, small, slashed(std::format("H{}", hangar)), kInk);
        }
    }
    // The first and the last stand; those between count up.
    for (const std::size_t i : {std::size_t{0}, layout.stands.size() - 1}) {
        const auto& stand = layout.nodes.at(static_cast<std::size_t>(layout.stands.at(i)));
        label(canvas, place(stand.position_m), 0.65F * capital_px, slashed(std::format("{}", i + 1)), kInk);
    }
    // Beyond each end stands the number that is painted there.
    for (const bool opposite : {false, true}) {
        const double end = (opposite ? 0.5 : -0.5) * airfield.length_m;
        const glm::vec2 outward = direction(airfield.heading_rad) * (opposite ? 1.0F : -1.0F);
        const double parallel = world::parallel_runway_m(airfield);
        const auto number = world::runway_designator(airfield, opposite);

        label(canvas, place({0.0, end}) + outward * 1.5F * capital_px, 1.1F * capital_px, slashed(number),
              kInk);
        if (parallel != 0)
            label(canvas, place({parallel, end}) + outward * 1.5F * capital_px, 1.1F * capital_px,
                  slashed(world::runway_designator(airfield, opposite, true)), kInk);
    }
    const glm::vec2 corner(view.size_px);
    scale_bar(canvas, {1.0F * capital_px, corner.y - 1.0F * capital_px}, capital_px,
              0.001 * 0.3048 / view.km_per_px, "FT");
    north_arrow(canvas, {corner.x - 1.5F * capital_px, corner.y - 1.0F * capital_px}, capital_px);
    return canvas.image();
}

} // namespace circuit::game
