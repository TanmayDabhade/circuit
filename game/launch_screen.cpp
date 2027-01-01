#include "game/launch_screen.h"

#include "aircraft/stores.h"
#include "game/flight_rules.h"
#include "game/key_list.h"
#include "game/text_canvas.h"
#include "game/text_entry.h"
#include "world/airport_layout.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <numbers>
#include <utility>

namespace circuit::game {
namespace {

using input::Key;

constexpr TextColor kBackground{0.035F, 0.042F, 0.05F, 1.0F};
constexpr TextColor kPanel{0.075F, 0.09F, 0.105F, 1.0F};
constexpr TextColor kGlass{0.055F, 0.068F, 0.08F, 0.88F};
constexpr TextColor kEdge{0.20F, 0.25F, 0.28F, 1.0F};
constexpr TextColor kText{0.92F, 0.95F, 0.96F, 1.0F};
constexpr TextColor kFaint{0.58F, 0.65F, 0.69F, 1.0F};
constexpr TextColor kAccent{0.55F, 0.85F, 0.92F, 1.0F};
constexpr TextColor kFocus{0.13F, 0.36F, 0.47F, 1.0F};
constexpr TextColor kChosen{0.11F, 0.20F, 0.25F, 1.0F};
constexpr TextColor kGreen{0.45F, 0.95F, 0.50F, 1.0F};
constexpr TextColor kAmber{1.0F, 0.76F, 0.25F, 1.0F};
constexpr TextColor kRed{1.0F, 0.45F, 0.40F, 1.0F};
constexpr TextColor kGo{0.10F, 0.52F, 0.26F, 1.0F};
constexpr TextColor kGoFocus{0.14F, 0.68F, 0.34F, 1.0F};
constexpr TextColor kNoGo{0.22F, 0.23F, 0.24F, 1.0F};

// Heights of a capital.
constexpr float kColumns = 92.0F;
constexpr float kRows = 54.0F;
constexpr float kLine = 1.95F;

constexpr double kPoundsPerKg = 1.0 / 0.45359237;
constexpr double kFeetPerMetre = 1.0 / 0.3048;
constexpr std::chrono::microseconds kPaintBudget{4000};

struct TimeOfDay {
    std::string_view name;
    std::chrono::minutes time;
};
// The sun sets at 18:00, as `--help` says. In the order of the day.
constexpr std::array<TimeOfDay, 6> kTimes{{
    {"Morning", std::chrono::minutes(7 * 60)},
    {"Noon", std::chrono::minutes(12 * 60)},
    {"Afternoon", kDefaultLocalTime},
    {"Sunset", std::chrono::minutes(17 * 60 + 45)},
    {"Dusk", std::chrono::minutes(18 * 60 + 30)},
    {"Night", std::chrono::minutes(21 * 60)},
}};
constexpr std::array<std::string_view, 8> kCallsigns{
    {"VIPER 1", "COBRA 1", "DAGGER 1", "HAVOC 1", "KNIGHT 1", "RAZOR 1", "SABRE 1", "TALON 1"}};
constexpr std::array<std::string_view, 5> kPages{
    {"1 MISSION", "2 AIRCRAFT", "3 PILOT", "4 SETUP", "5 ONLINE"}};
constexpr std::size_t kMostNameLetters = 16; ///< Fits beside the pages.

/// The next one of `count` choices, from the last to the first.
std::size_t next(std::size_t index, int direction, std::size_t count) {
    return (index + count + static_cast<std::size_t>(direction + static_cast<int>(count))) % count;
}

std::string upper(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return result;
}

std::string_view name_of(rendering::GraphicsQuality quality) {
    switch (quality) {
    case rendering::GraphicsQuality::kLow:
        return "LOW";
    case rendering::GraphicsQuality::kBalanced:
        return "BALANCED";
    case rendering::GraphicsQuality::kHigh:
        return "HIGH";
    }
    return "";
}

TextColor color_of(Qualification qualification) {
    switch (qualification) {
    case Qualification::kQ1:
        return kGreen;
    case Qualification::kQ2:
        return kAmber;
    case Qualification::kQ3:
        return kRed;
    case Qualification::kNotEvaluated:
        break;
    }
    return kFaint;
}

std::string hours(double seconds) {
    const auto minutes = static_cast<long>(seconds / 60.0);
    return std::format("{}+{:02}", minutes / 60, minutes % 60);
}

/// "2X GBU-12"
std::string words_for(const aircraft::StoreFit& fit) {
    if (fit.type == nullptr) {
        return "EMPTY";
    }
    return fit.count > 1 ? std::format("{}X {}", fit.count, fit.type->name) : std::string(fit.type->name);
}

/// The marks that turn a line with choices: two arrow heads.
void arrows(UiPanel& panel, float left, float right, float middle, float capital) {
    const float reach = 0.45F * capital;
    for (const auto& [tip, way] : {std::pair{left, 1.0F}, std::pair{right, -1.0F}}) {
        panel.line({tip, middle}, {tip + way * reach, middle - reach}, 0.14F * capital, kAccent);
        panel.line({tip, middle}, {tip + way * reach, middle + reach}, 0.14F * capital, kAccent);
    }
}

} // namespace

std::string name_of_time(std::chrono::minutes time) {
    const auto named = std::ranges::find(kTimes, time, &TimeOfDay::time);
    const std::string clock = std::format("{:02}:{:02}", time.count() / 60, time.count() % 60);
    return named == kTimes.end() ? clock : std::format("{}, {}", named->name, clock);
}

std::string_view words_for(StartPlace start) {
    switch (start) {
    case StartPlace::kRunway:
        return "On the runway";
    case StartPlace::kStand:
        return "Parked";
    case StartPlace::kAir:
        return "In the air";
    case StartPlace::kCarrier:
        return "On the carrier";
    }
    return "";
}

LaunchScreen::LaunchScreen(const Settings& settings, FlightPlan plan, std::vector<AircraftChoice> aircraft,
                           const world::TerrainFunction& world, Logbook& logbook)
    : settings_(settings), plan_(std::move(plan)), aircraft_(std::move(aircraft)), world_(&world),
      logbook_(&logbook), relief_(world), photo_(world), chart_centre_km_(plan_.airport.centre_km) {
    leave_carrier_if_needed();
}

void LaunchScreen::leave_carrier_if_needed() {
    if (!aircraft().configuration.launch_bar && plan_.start == StartPlace::kCarrier) {
        plan_.start = StartPlace::kRunway;
        chart_changed_ = true;
    }
}

const AircraftChoice& LaunchScreen::aircraft() const {
    return *std::ranges::find(aircraft_, plan_.aircraft_id, &AircraftChoice::id);
}

const AircraftChoice* LaunchScreen::flyable(std::string_view id) const {
    const auto found = std::ranges::find(aircraft_, id, &AircraftChoice::id);
    return found == aircraft_.end() || !found->has_model ? nullptr : &*found;
}

std::size_t LaunchScreen::airport_index() const {
    const auto& airports = world_->airfields();
    const auto found = std::ranges::find(airports, plan_.airport.ident, &world::Airfield::ident);
    return static_cast<std::size_t>(found - airports.begin());
}

void LaunchScreen::show(Page page) {
    page_ = page;
    leave_line();
    drag_ = Drag::kNone;
}

std::optional<std::string> LaunchScreen::obstacle() const {
    if (!aircraft().has_model) {
        return "NO 3D MODEL YET, CANNOT BE FLOWN";
    }
    for (const aircraft::LoadoutRemark& remark : aircraft::remarks(aircraft().configuration, plan_.loadout)) {
        if (remark.forbidden) {
            return remark.text;
        }
    }
    return std::nullopt;
}

std::string LaunchScreen::load_name() const {
    const auto presets = aircraft::loadout_presets(plan_.loadout.carriage());
    const auto found = std::ranges::find(presets, plan_.loadout, &aircraft::LoadoutPreset::loadout);
    return found != presets.end() ? std::string(found->name) : "CUSTOM LOAD";
}

// ---------------------------------------------------------------------------------------------- What it
// shows

LaunchScreen::Layout LaunchScreen::layout(glm::uvec2 window_px) {
    const glm::vec2 window(window_px);
    Layout result;
    result.window = window;
    result.capital = std::min(window.x / kColumns, window.y / kRows);
    result.header = std::floor(4.0F * result.capital);
    result.footer = std::floor(window.y - 5.4F * result.capital);
    return result;
}

UiPanel& LaunchScreen::panel(glm::vec2 from, glm::vec2 to, bool glass) {
    if (used_panels_ == panels_.size()) {
        panels_.emplace_back();
    }
    UiPanel& result = panels_[used_panels_++];
    result.elements.clear();
    result.left_top_px = glm::ivec2(glm::floor(from));
    result.size_px = glm::uvec2(glm::max(glm::floor(to) - glm::floor(from), glm::vec2(1.0F)));
    const glm::vec2 size(result.size_px);
    result.fill({0.0F, 0.0F}, size, kEdge);
    if (glass) {
        result.elements.clear();
    }
    const float edge = std::max(1.0F, std::round(0.08F * capital_));
    result.fill(glm::vec2(glass ? 0.0F : edge), size - (glass ? 0.0F : edge), glass ? kGlass : kPanel);
    return result;
}

void LaunchScreen::add_control(const UiPanel& panel, Choice choice, glm::vec2 from, glm::vec2 to,
                               float backwards_until) {
    const glm::vec2 corner(panel.left_top_px);
    controls_.push_back({choice, corner + from, corner + to, corner.x + backwards_until});
}

float LaunchScreen::choice_line(UiPanel& panel, float top, Choice choice, std::string_view name,
                                std::string_view value) {
    const float c = capital_;
    const float width = static_cast<float>(panel.size_px.x);
    const float bottom = top + kLine * c;
    const float middle = (top + bottom) / 2.0F;
    if (focused(choice)) {
        panel.fill({0.5F * c, top}, {width - 0.5F * c, bottom}, kFocus);
    }
    panel.text({1.0F * c, middle - 0.42F * c}, 0.84F * c, name, kFaint);
    const float left = 1.0F * c + std::max(6.6F * c, text_width_px(name, 0.84F * c) + c);
    arrows(panel, left, width - c, middle, c);
    panel.text_centred({(left + width - c) / 2.0F, middle}, 0.88F * c, value, kText);
    add_control(panel, choice, {0.5F * c, top}, {width - 0.5F * c, bottom}, left + 1.6F * c);
    return bottom;
}

void LaunchScreen::describe_header(const Layout& at) {
    const float c = at.capital;
    UiPanel& header = panel({0.0F, 0.0F}, {at.window.x, at.header});
    header.text({1.4F * c, 1.1F * c}, 1.8F * c, "CIRCUIT", kAccent);
    float left = 15.0F * c;
    for (std::size_t i = 0; i < kPages.size(); ++i) {
        const glm::vec2 from(left, 0.7F * c);
        const glm::vec2 to(left + 11.0F * c, 3.3F * c);
        header.fill(from, to, static_cast<std::size_t>(page_) == i ? kFocus : kChosen);
        header.text_centred((from + to) / 2.0F, 0.95F * c, kPages.at(i),
                            static_cast<std::size_t>(page_) == i ? kText : kFaint);
        add_control(header, {Item::kPage, i}, from, to, 0.0F);
        left += 11.4F * c;
    }
    const Qualification grade = qualification(*logbook_);
    const float right = at.window.x - 1.4F * c;
    header.text_right({right, 1.45F * c}, 1.1F * c, name_of(grade), color_of(grade));
    header.text_right({right - 4.0F * c, 0.85F * c}, 0.95F * c, logbook_->callsign, kText);
    header.text_right({right - 4.0F * c, 2.25F * c}, 0.75F * c, pilot_level(*logbook_).name, kFaint);
}

void LaunchScreen::describe_footer(const Layout& at) {
    const float c = at.capital;
    UiPanel& footer = panel({0.0F, at.footer}, at.window);
    const auto problem = obstacle();
    const double pounds = aircraft::takeoff_mass_kg(aircraft().configuration, plan_.loadout) * kPoundsPerKg;
    footer.text({1.4F * c, 1.0F * c}, 1.0F * c,
                aircraft().has_model
                    ? std::format("{}   {}   GW {:.0f} LB{}", aircraft().name, load_name(), pounds,
                                  plan_.loadout.carriage().category_three == 0 ? ""
                                  : plan_.loadout.category_three()             ? "   CAT III"
                                                                               : "   CAT I")
                    : aircraft().name,
                kText);
    footer.text({1.4F * c, 3.1F * c}, 0.9F * c,
                std::format("{}   {}   RWY {}   {}   {}", plan_.airport.ident, upper(plan_.airport.name),
                            world::runway_designator(plan_.airport), upper(words_for(plan_.start)),
                            upper(name_of_time(plan_.local_time))),
                kFaint);
    const glm::vec2 from(at.window.x - 16.0F * c, 0.8F * c);
    const glm::vec2 to(at.window.x - 1.4F * c, 4.6F * c);
    footer.fill(from, to, problem ? kNoGo : focused({Item::kFly, 0}) ? kGoFocus : kGo);
    footer.text_centred((from + to) / 2.0F, 1.7F * c, "FLY", problem ? kFaint : kText);
    if (problem) {
        footer.text_right({from.x - c, 2.3F * c}, 0.8F * c, *problem, kRed);
    }
    add_control(footer, {Item::kFly, 0}, from, to, 0.0F);
}

ChartView LaunchScreen::chart_view() const {
    return {chart_centre_km_, chart_width_km_ / chart_size_.x, chart_size_};
}

void LaunchScreen::describe_mission(const Layout& at) {
    const float c = at.capital;
    const float gap = 0.6F * c;
    const float split = std::floor(at.window.x * 0.47F);
    UiPanel& map = panel({gap, at.header + gap}, {split, at.footer - gap});
    const glm::vec2 inset(0.5F * c, 2.4F * c);
    map.text({c, 0.75F * c}, 0.9F * c, "AREA OF OPERATIONS", kAccent);
    map.text_right({static_cast<float>(map.size_px.x) - c, 0.8F * c}, 0.7F * c,
                   "CLICK A FIELD, DRAG, WHEEL TO ZOOM", kFaint);
    const glm::uvec2 size(glm::max(glm::vec2(map.size_px) - inset - 0.5F * c, glm::vec2(8.0F)));
    chart_from_ = glm::vec2(map.left_top_px) + glm::floor(inset);
    if (size != chart_size_) {
        chart_size_ = size;
        chart_changed_ = true;
    }
    if (chart_changed_) {
        relief_.request(chart_view());
        chart_ = std::make_shared<const core::Image>(area_chart(
            relief_, chart_view(), world_->airfields(), airport_index(), 0.85F * c,
            ShipMark{track_.position_km(0.0), track_.course_rad(), plan_.start == StartPlace::kCarrier}));
        chart_changed_ = false;
    }
    map.picture(glm::floor(inset), chart_);

    const world::Airfield& field = plan_.airport;
    const float bottom_height = 18.6F * c;
    const float bottom = at.footer - gap - bottom_height;
    UiPanel& view = panel({split + gap, at.header + gap}, {at.window.x - gap, bottom - gap});
    const glm::vec2 photo_from = glm::floor(glm::vec2(0.5F * c, 2.4F * c));
    photo_.request(field,
                   glm::uvec2(glm::max(glm::vec2(view.size_px) - photo_from - 0.5F * c, glm::vec2(8.0F))));
    view.text({c, 0.75F * c}, 0.9F * c, upper(field.name), kText);
    view.text_right({static_cast<float>(view.size_px.x) - c, 0.8F * c}, 0.8F * c, name_of(side_of(field)),
                    kAccent);
    if (const auto photo = photo_.image()) {
        view.picture(photo_from, photo);
    } else {
        view.text_centred(glm::vec2(view.size_px) / 2.0F, 0.9F * c, "IMAGERY LOADING", kFaint);
    }

    UiPanel& facts = panel({split + gap, bottom}, {at.window.x - gap, at.footer - gap});
    float top = 0.7F * c;
    top = choice_line(facts, top, {Item::kAirport, 0}, "AIRFIELD",
                      std::format("{}  {}", field.ident, upper(field.name)));
    top = choice_line(facts, top, {Item::kStart, 0}, "START", upper(words_for(plan_.start)));
    top = choice_line(facts, top, {Item::kTime, 0}, "LOCAL TIME",
                      upper(name_of_time(plan_.local_time)) + (online_.leads ? "" : ", AS THE HOST"));
    top += 0.9F * c;
    const auto row = [&](std::string_view name, const std::string& text) {
        facts.text({c, top}, 0.8F * c, name, kFaint);
        facts.text({9.0F * c, top}, 0.8F * c, text, kText);
        top += 1.62F * c;
    };
    row("POSITION", position_text(field.centre_km));
    row("ELEV", std::format("{:.0f} FT MSL", field.elevation_m * kFeetPerMetre));
    row("RUNWAY", std::format("{}/{}   {:.0f} X {:.0f} FT", world::runway_designator(field),
                              world::runway_designator(field, true), field.length_m * kFeetPerMetre,
                              field.runway_width_m() * kFeetPerMetre));
    row("PARKING", std::format("{} STANDS", field.stands));
    // The nearest one of the other side, or of this side for a neutral field.
    const world::Airfield* threat = nullptr;
    for (const world::Airfield& other : world_->airfields()) {
        const bool wanted = side_of(other) == (side_of(field) == Side::kRed ? Side::kBlue : Side::kRed);
        if (wanted && (threat == nullptr || glm::distance(other.centre_km, field.centre_km) <
                                                glm::distance(threat->centre_km, field.centre_km))) {
            threat = &other;
        }
    }
    if (threat != nullptr) {
        const BearingRange way = bearing_range(field.centre_km, threat->centre_km);
        row("OPPOSING", std::format("{} {}   {:03.0f}T/{:.0f} NM", threat->ident, upper(threat->name),
                                    way.bearing_deg, way.range_nm));
    }
}

void LaunchScreen::describe_aircraft(const Layout& at) {
    const float c = at.capital;
    const float gap = 0.6F * c;
    UiPanel& left = panel({gap, at.header + gap}, {23.0F * c, at.footer - gap}, true);
    const float left_width = static_cast<float>(left.size_px.x);
    float top = 0.9F * c;
    const auto option = [&](Choice choice, std::string_view name, bool chosen, const TextColor& color) {
        const glm::vec2 from(0.5F * c, top);
        const glm::vec2 to(left_width - 0.5F * c, top + kLine * c);
        if (focused(choice) || chosen) {
            left.fill(from, to, focused(choice) ? kFocus : kChosen);
        }
        if (chosen) {
            left.fill(from, {from.x + 0.3F * c, to.y}, kAccent);
        }
        left.text({1.4F * c, top + 0.55F * c}, 0.88F * c, name, color);
        add_control(left, choice, from, to, 0.0F);
        top += (kLine + 0.12F) * c;
    };
    left.text({c, top}, 0.9F * c, "AIRCRAFT", kAccent);
    top += 1.8F * c;
    for (std::size_t i = 0; i < aircraft_.size(); ++i) {
        option({Item::kAircraft, i}, upper(aircraft_[i].name), aircraft_[i].id == plan_.aircraft_id,
               aircraft_[i].has_model ? kText : kFaint);
    }
    const float width = left_width - 2.0F * c;
    if (!aircraft().has_model) {
        top += c;
        for (const std::string& line :
             wrapped("THIS AIRCRAFT HAS NO 3D MODEL YET, SO IT CANNOT BE FLOWN", 0.8F * c, width)) {
            left.text({c, top}, 0.8F * c, line, kAmber);
            top += 1.4F * c;
        }
        return;
    }
    top += 1.0F * c;
    left.text({c, top}, 0.9F * c, "MISSION LOAD", kAccent);
    top += 1.8F * c;
    const auto presets = aircraft::loadout_presets(plan_.loadout.carriage());
    std::string_view purpose = "Your own load, station by station";
    for (std::size_t i = 0; i < presets.size(); ++i) {
        const bool chosen = presets[i].loadout == plan_.loadout;
        option({Item::kPreset, i}, presets[i].name, chosen, kText);
        if (chosen) {
            purpose = presets[i].purpose;
        }
    }
    top += 0.8F * c;
    for (const std::string& line : wrapped(upper(purpose), 0.75F * c, width)) {
        left.text({c, top}, 0.75F * c, line, kFaint);
        top += 1.35F * c;
    }

    UiPanel& right =
        panel({at.window.x - 26.0F * c, at.header + gap}, {at.window.x - gap, at.footer - gap}, true);
    const float right_width = static_cast<float>(right.size_px.x);
    top = 0.9F * c;
    right.text({c, top}, 0.9F * c, "STORES", kAccent);
    right.text_right({right_width - c, top + 0.1F * c}, 0.7F * c,
                     plan_.aircraft_id == "f16c" ? "LEFT WING TIP IS 1" : "FROM LEFT TO RIGHT", kFaint);
    top += 1.7F * c;
    for (std::size_t i = 0; i < plan_.loadout.station_count(); ++i) {
        const auto station = static_cast<aircraft::Station>(i);
        top = choice_line(right, top, {Item::kStation, i}, plan_.loadout.name_of(station),
                          words_for(plan_.loadout.at(station)));
    }
    top += 0.9F * c;
    const aircraft::Loadout& load = plan_.loadout;
    const double gross_kg = aircraft::takeoff_mass_kg(aircraft().configuration, load);
    const double most_kg = load.carriage().max_takeoff_mass_kg;
    const auto row = [&](std::string_view name, const std::string& text, const TextColor& color = kText) {
        right.text({c, top}, 0.8F * c, name, kFaint);
        right.text_right({right_width - c, top}, 0.8F * c, text, color);
        top += 1.45F * c;
    };
    row("GROSS WEIGHT", std::format("{:.0f} LB", gross_kg * kPoundsPerKg), gross_kg > most_kg ? kRed : kText);
    const float bar = (right_width - 2.0F * c);
    const auto part = static_cast<float>(std::min(gross_kg / most_kg, 1.0));
    right.fill({c, top - 0.25F * c}, {c + bar, top + 0.15F * c}, kChosen);
    right.fill({c, top - 0.25F * c}, {c + bar * part, top + 0.15F * c}, gross_kg > most_kg ? kRed : kGreen);
    top += 0.7F * c;
    row("MAX TAKEOFF", std::format("{:.0f} LB", most_kg * kPoundsPerKg));
    row("EXTERNAL FUEL", std::format("{:.0f} LB", load.fuel_kg() * kPoundsPerKg));
    if (load.carriage().category_three != 0) {
        row("STORES CONFIG", load.category_three() ? "CAT III" : "CAT I",
            load.category_three() ? kAmber : kGreen);
    }
    top += 0.3F * c;
    for (const aircraft::LoadoutRemark& remark : aircraft::remarks(aircraft().configuration, load)) {
        for (const std::string& line : wrapped(remark.text, 0.72F * c, right_width - 2.0F * c)) {
            right.text({c, top}, 0.72F * c, line, remark.forbidden ? kRed : kAmber);
            top += 1.25F * c;
        }
    }
    const float middle =
        (static_cast<float>(left.left_top_px.x) + left_width + static_cast<float>(right.left_top_px.x)) /
        2.0F;
    UiPanel& hint =
        panel({middle - 13.0F * c, at.footer - gap - 1.8F * c}, {middle + 13.0F * c, at.footer - gap}, true);
    hint.text_centred(glm::vec2(hint.size_px) / 2.0F, 0.75F * c, "DRAG TO TURN, WHEEL TO COME CLOSER",
                      kFaint);
}

void LaunchScreen::describe_pilot(const Layout& at) {
    const float c = at.capital;
    const float gap = 0.6F * c;
    const float split = std::floor(at.window.x * 0.47F);
    const Logbook& book = *logbook_;
    UiPanel& card = panel({gap, at.header + gap}, {split, at.footer - gap});
    const float width = static_cast<float>(card.size_px.x);
    card.text({c, 0.9F * c}, 0.9F * c, "PILOT", kAccent);
    float top = choice_line(card, 2.6F * c, {Item::kCallsign, 0}, "CALLSIGN", book.callsign);
    top += 1.4F * c;
    const Qualification grade = qualification(book);
    card.text({c, top}, 3.2F * c, name_of(grade), color_of(grade));
    card.text({12.0F * c, top + 0.1F * c}, 0.9F * c, meaning_of(grade), color_of(grade));
    const auto mean = mean_score(book);
    card.text({12.0F * c, top + 1.9F * c}, 0.8F * c,
              mean ? std::format("MEAN OF THE LAST {}: {:.0f} OF 1000", book.recent.size(), *mean)
                   : "NO LANDINGS YET",
              kFaint);
    top += 5.0F * c;
    const auto row = [&](std::string_view name, const std::string& text) {
        card.text({c, top}, 0.9F * c, name, kFaint);
        card.text_right({width - c, top}, 0.9F * c, text, kText);
        top += 1.8F * c;
    };
    row("LEVEL", std::string(pilot_level(book).name));
    row("SORTIES", std::to_string(book.sorties));
    row("FLIGHT TIME", hours(book.airborne_s));
    row("LANDINGS", std::to_string(book.landings));
    row("BEST LANDING", std::format("{} POINTS", book.best_score));
    row("AIRCRAFT LOST", std::to_string(book.crashes));
    top += 1.0F * c;
    if (const PilotLevel* const level = next_level(book)) {
        card.text({c, top}, 0.9F * c, std::format("NEXT: {}", level->name), kAccent);
        top += 1.9F * c;
        const auto progress = [&](std::string_view name, double done, double needed,
                                  const std::string& text) {
            const auto part = static_cast<float>(needed > 0.0 ? std::min(done / needed, 1.0) : 1.0);
            card.text({c, top}, 0.8F * c, name, kFaint);
            card.fill({10.0F * c, top + 0.1F * c}, {width - 10.0F * c, top + 0.7F * c}, kChosen);
            card.fill({10.0F * c, top + 0.1F * c}, {10.0F * c + (width - 20.0F * c) * part, top + 0.7F * c},
                      part < 1.0F ? kAccent : kGreen);
            card.text_right({width - c, top}, 0.8F * c, text, kText);
            top += 1.6F * c;
        };
        progress("SORTIES", book.sorties, level->sorties,
                 std::format("{} OF {}", book.sorties, level->sorties));
        progress("LANDINGS", book.landings, level->landings,
                 std::format("{} OF {}", book.landings, level->landings));
        progress("TIME", book.airborne_s, level->hours * 3600.0,
                 std::format("{} OF {}", hours(book.airborne_s), hours(level->hours * 3600.0)));
    }

    UiPanel& log = panel({split + gap, at.header + gap}, {at.window.x - gap, at.footer - gap});
    const float log_width = static_cast<float>(log.size_px.x);
    log.text({c, 0.9F * c}, 0.9F * c, "LAST LANDINGS", kAccent);
    const std::array<float, 4> ends{{0.40F * log_width, 0.60F * log_width, 0.80F * log_width, log_width - c}};
    top = 3.0F * c;
    log.text({c, top}, 0.75F * c, "FIELD", kFaint);
    log.text_right({ends[1], top}, 0.75F * c, "SINK FT/MIN", kFaint);
    log.text_right({ends[2], top}, 0.75F * c, "OFF CL FT", kFaint);
    log.text_right({ends[3], top}, 0.75F * c, "POINTS", kFaint);
    top += 1.7F * c;
    if (book.recent.empty()) {
        log.text({c, top + 0.4F * c}, 0.9F * c, "FLY A CIRCUIT AND LAND TO GET YOUR FIRST GRADE", kText);
    }
    for (std::size_t i = book.recent.size(); i-- > 0;) {
        const LogEntry& entry = book.recent[i];
        log.text({c, top}, 0.9F * c,
                 entry.wire ? std::format(
                                  "{} {}", entry.airport,
                                  name_of(grade_pass(*entry.wire, entry.sink_m_s, entry.centreline_offset_m)))
                            : entry.airport,
                 kText);
        if (entry.crashed) {
            log.text_right({ends[2], top}, 0.9F * c, "AIRCRAFT LOST", kRed);
        } else {
            log.text_right({ends[1], top}, 0.9F * c,
                           std::format("{:.0f}", entry.sink_m_s * 60.0 * kFeetPerMetre), kText);
            log.text_right({ends[2], top}, 0.9F * c,
                           std::format("{:.0f}", std::abs(entry.centreline_offset_m) * kFeetPerMetre), kText);
        }
        log.text_right({ends[3], top}, 0.9F * c, std::to_string(entry.score), entry.crashed ? kRed : kText);
        top += 1.9F * c;
    }
}

void LaunchScreen::describe_setup(const Layout& at) {
    const float c = at.capital;
    const float gap = 0.6F * c;
    const float split = std::floor(at.window.x * 0.47F);
    UiPanel& setup = panel({gap, at.header + gap}, {split, at.footer - gap});
    setup.text({c, 0.9F * c}, 0.9F * c, "SETUP", kAccent);
    float top = 2.6F * c;
    top = choice_line(setup, top, {Item::kQuality, 0}, "GRAPHICS", name_of(settings_.quality)) + 0.2F * c;
    top = choice_line(setup, top, {Item::kVolume, 0}, "SOUND",
                      settings_.volume > 0.0 ? std::format("{:.0f}%", settings_.volume * 100.0) : "OFF") +
          0.2F * c;
    top = choice_line(setup, top, {Item::kFullscreen, 0}, "FULLSCREEN", settings_.fullscreen ? "ON" : "OFF") +
          0.2F * c;
    top = choice_line(setup, top, {Item::kVisor, 0}, "VISOR", settings_.tinted_visor ? "TINTED" : "CLEAR") +
          0.2F * c;
    top = choice_line(setup, top, {Item::kClouds, 0}, "CLOUDS", upper(name_of(settings_.clouds))) + 0.2F * c;
    if (!head_status_.empty()) {
        const double gain = settings_.head_tracking_gain;
        top = choice_line(setup, top, {Item::kHeadTracking, 0}, "HEADPHONES TURN HEAD",
                          gain > 0.0 ? std::format("{:.0f} X", gain) : "OFF") +
              0.2F * c;
        setup.text({c, top + 0.3F * c}, 0.75F * c, head_status_, kFaint);
        top += 1.8F * c;
    }
    top += 0.6F * c;
    setup.text({c, top}, 0.75F * c,
               "GRAPHICS AND CLOUDS APPLY TO THE NEXT FLIGHT. LOW AND CLEAR ARE THE FASTEST.", kFaint);
    top += 2.4F * c;
    const glm::vec2 from(0.5F * c, top);
    const glm::vec2 to(static_cast<float>(setup.size_px.x) - 0.5F * c, top + 2.4F * c);
    setup.fill(from, to, focused({Item::kQuit, 0}) ? kFocus : kChosen);
    setup.text_centred((from + to) / 2.0F, 0.95F * c, "QUIT", kText);
    add_control(setup, {Item::kQuit, 0}, from, to, 0.0F);

    UiPanel& keys = panel({split + gap, at.header + gap}, {at.window.x - gap, at.footer - gap});
    keys.text({c, 0.9F * c}, 0.9F * c, "KEYS IN FLIGHT", kAccent);
    top = 3.0F * c;
    for (const auto& [key, meaning] : key_list()) {
        keys.text({c, top}, 0.85F * c, key, kAccent);
        keys.text({14.0F * c, top}, 0.85F * c, meaning, kText);
        top += 1.9F * c;
    }
}

float LaunchScreen::text_line(UiPanel& panel, float top, Item item, std::string_view name,
                              std::string_view text) {
    const float c = capital_;
    const Choice choice{item, 0};
    const glm::vec2 from(0.5F * c, top);
    const glm::vec2 to(static_cast<float>(panel.size_px.x) - 0.5F * c, top + 2.4F * c);
    panel.text({1.0F * c, top + 0.75F * c}, 0.84F * c, name, kFaint);
    const glm::vec2 field(1.0F * c + std::max(9.0F * c, text_width_px(name, 0.84F * c) + c), from.y);
    panel.fill(field, to, focused(choice) ? kFocus : kChosen);
    // The end of a long one, where the writing goes on.
    std::string shown = std::string(text) + (focused(choice) ? "_" : "");
    while (shown.size() > 1 && text_width_px(shown, 0.9F * c) > to.x - field.x - 1.6F * c) {
        shown.erase(0, 1);
    }
    panel.text({field.x + 0.8F * c, top + 0.75F * c}, 0.9F * c, shown, kText);
    add_control(panel, choice, from, to, 0.0F);
    return to.y + 0.4F * c;
}

float LaunchScreen::button(UiPanel& panel, float top, Choice choice, std::string_view name, bool primary) {
    const float c = capital_;
    const glm::vec2 from(0.5F * c, top);
    const glm::vec2 to(static_cast<float>(panel.size_px.x) - 0.5F * c, top + 2.4F * c);
    const TextColor& color = primary ? focused(choice) ? kGoFocus : kGo : focused(choice) ? kFocus : kChosen;
    panel.fill(from, to, color);
    panel.text_centred((from + to) / 2.0F, 0.95F * c, name, kText);
    add_control(panel, choice, from, to, 0.0F);
    return to.y + 0.4F * c;
}

void LaunchScreen::describe_online(const Layout& at) {
    const float c = at.capital;
    const float gap = 0.6F * c;
    const float split = std::floor(at.window.x * 0.47F);
    UiPanel& left = panel({gap, at.header + gap}, {split, at.footer - gap});
    const float width = static_cast<float>(left.size_px.x);
    left.text({c, 0.9F * c}, 0.9F * c, "FLY WITH FRIENDS", kAccent);
    float top = text_line(left, 2.6F * c, Item::kName, "CALLSIGN", logbook_->callsign);
    for (std::size_t i = 0; i < 2; ++i) {
        const auto team = static_cast<net::Team>(i);
        const Choice choice{Item::kTeam, i};
        const float half = width / 2.0F;
        const glm::vec2 from(0.5F * c + static_cast<float>(i) * half, top);
        const glm::vec2 to(from.x + half - c, top + 3.2F * c);
        left.fill(from, to, focused(choice) ? kFocus : kChosen);
        if (team == team_) {
            left.fill(from, {to.x, from.y + 0.35F * c}, team_color(team));
        }
        left.text_centred((from + to) / 2.0F, 1.05F * c, i == 0 ? "BLUE TEAM" : "RED TEAM",
                          team == team_ ? team_color(team) : kFaint);
        add_control(left, choice, from, to, 0.0F);
    }
    top += 4.4F * c;
    describe_invitation(left, top);

    UiPanel& right = panel({split + gap, at.header + gap}, {at.window.x - gap, at.footer - gap});
    const glm::vec2 size(right.size_px);
    if (!online_.joined) {
        right.text({c, 0.9F * c}, 0.9F * c, "HOW IT WORKS", kAccent);
        float line = 3.0F * c;
        for (const std::string_view text :
             {"1. ONE OF YOU HOSTS A GAME AND COPIES THE INVITATION.",
              "2. SEND IT TO YOUR FRIENDS. THEY PASTE IT HERE AND JOIN.",
              "3. CHOOSE A TEAM, AN AIRCRAFT AND A FIELD, AND PRESS FLY.",
              "FRIENDS IN THE SAME NETWORK SEE THE GAME IN THE LIST, WITHOUT AN INVITATION.",
              "THE INVITATION HOLDS THE ADDRESS OF THE HOST. GIVE IT TO FRIENDS ONLY."}) {
            for (const std::string& part : wrapped(text, 0.85F * c, size.x - 2.0F * c)) {
                right.text({c, line}, 0.85F * c, part, kText);
                line += 1.6F * c;
            }
            line += 0.8F * c;
        }
        return;
    }
    const float teams_end = describe_teams(right, online_.roster, online_.own_id, 0.9F * c, c);
    const float field = size.y - 3.2F * c;
    text_line(right, field, Item::kMessage, "MESSAGE", message_);
    // The last messages, upwards from the line to write into.
    std::vector<std::pair<std::string, TextColor>> lines;
    for (const Multiplayer::News& each : online_.news) {
        for (std::string& part : wrapped(each.text, 0.85F * c, size.x - 2.0F * c)) {
            lines.emplace_back(std::move(part),
                               each.kind == net::Event::Kind::kToAll || each.kind == net::Event::Kind::kToTeam
                                   ? team_color(each.team)
                                   : kFaint);
        }
    }
    constexpr std::size_t kMostLines = 7;
    float line = field - 1.8F * c;
    for (std::size_t i = 0; i < std::min(lines.size(), kMostLines) && line > teams_end; ++i) {
        const auto& [text, color] = lines[lines.size() - 1 - i];
        right.text({c, line}, 0.85F * c, text, color);
        line -= 1.6F * c;
    }
}

void LaunchScreen::describe_invitation(UiPanel& left, float top) {
    const float c = capital_;
    const float width = static_cast<float>(left.size_px.x);
    const auto paragraph = [&](std::string_view text, const TextColor& color) {
        for (const std::string& line : wrapped(text, 0.82F * c, width - 2.0F * c)) {
            left.text({c, top}, 0.82F * c, line, color);
            top += 1.5F * c;
        }
        top += 0.6F * c;
    };
    if (!online_.status.empty()) {
        paragraph(upper(online_.status), online_.trouble ? kAmber : online_.joined ? kGreen : kText);
    }
    if (!online_.active) {
        top = button(left, top, {Item::kHost, 0}, "HOST A GAME", true) + 0.8F * c;
        top = text_line(left, top, Item::kInvitation, "INVITATION", invitation_);
        top = button(left, top, {Item::kJoin, 0}, "JOIN WITH THE INVITATION") + 0.8F * c;
        left.text({c, top}, 0.9F * c, "GAMES IN THIS NETWORK", kAccent);
        top += 1.9F * c;
        if (online_.nearby.empty()) {
            paragraph("NONE SO FAR", kFaint);
        }
        constexpr std::size_t kMostShown = 4;
        for (std::size_t i = 0; i < std::min(online_.nearby.size(), kMostShown); ++i) {
            top = button(left, top, {Item::kJoinHere, i}, online_.nearby[i]);
        }
        return;
    }
    if (!online_.code.empty()) {
        left.text({c, top}, 0.9F * c, "INVITATION", kAccent);
        top += 1.9F * c;
        for (const std::string& line : wrapped(online_.code, 1.2F * c, width - 2.0F * c)) {
            left.text({c, top}, 1.2F * c, line, kText);
            top += 2.1F * c;
        }
        top = button(left, top + 0.3F * c, {Item::kCopy, 0}, "COPY INVITATION", true) + 0.4F * c;
        paragraph("SEND IT TO YOUR FRIENDS. THEY PASTE IT ON THIS PAGE AND JOIN.", kFaint);
        if (!online_.reach.empty()) {
            paragraph(upper(online_.reach), kFaint);
        }
    }
    button(left, top, {Item::kLeave, 0}, "LEAVE THE GAME");
}

void LaunchScreen::describe(const Layout& at) {
    capital_ = at.capital;
    controls_.clear();
    used_panels_ = 0;
    // References to panels are held while others are added.
    constexpr std::size_t kMostPanels = 6;
    panels_.resize(kMostPanels);
    if (page_ != Page::kAircraft) { // There may be a model behind the others.
        UiPanel& background = panel({0.0F, 0.0F}, at.window);
        background.elements.clear();
        background.fill({0.0F, 0.0F}, at.window, kBackground);
    }
    switch (page_) {
    case Page::kMission:
        describe_mission(at);
        break;
    case Page::kAircraft:
        describe_aircraft(at);
        break;
    case Page::kPilot:
        describe_pilot(at);
        break;
    case Page::kSetup:
        describe_setup(at);
        break;
    case Page::kOnline:
        describe_online(at);
        break;
    }
    describe_footer(at);
    describe_header(at);
    for (std::size_t i = used_panels_; i < panels_.size(); ++i) {
        panels_[i] = {};
    }
}

// ------------------------------------------------------------------------------------------- What it listens
// to

void LaunchScreen::select_airport(std::size_t index) {
    plan_.airport = world_->airfields().at(index);
    chart_changed_ = true;
    // Into view, if it is not.
    const glm::dvec2 px = chart_view().px_from_map(plan_.airport.centre_km);
    const glm::dvec2 size(chart_size_);
    if (!(px.x > 0.06 * size.x && px.y > 0.06 * size.y && px.x < 0.94 * size.x && px.y < 0.94 * size.y)) {
        chart_centre_km_ = plan_.airport.centre_km;
    }
}

void LaunchScreen::go_to_team() {
    if (const auto index =
            airfield_for(team_, plan_.airport.ident, online_.roster, online_.own_id, world_->airfields())) {
        select_airport(*index);
        if (plan_.start == StartPlace::kCarrier) {
            plan_.start = StartPlace::kRunway;
        }
    }
}

void LaunchScreen::set_online(OnlineView view) {
    const bool arrived = !online_.joined && view.joined && !view.roster.players.empty();
    const bool waiting = view.joined && view.roster.players.empty();
    online_ = std::move(view);
    if (waiting) {
        online_.joined = false; // For this page, until it is known who is there.
    }
    if (arrived) {
        go_to_team();
    }
    if (online_.joined && !online_.leads) {
        plan_.local_time = std::chrono::minutes(online_.roster.conditions.local_time_min);
    }
}

void LaunchScreen::set_invitation(std::string_view code) {
    invitation_.clear();
    type_into(invitation_, code, net::kMaxTextBytes);
}

std::string LaunchScreen::take_message() {
    return std::exchange(message_, {});
}

std::string* LaunchScreen::text() {
    switch (focus_.item) {
    case Item::kName:
        return &logbook_->callsign;
    case Item::kInvitation:
        return &invitation_;
    case Item::kMessage:
        return &message_;
    default:
        return nullptr;
    }
}

bool LaunchScreen::wants_text() const {
    return focus_.item == Item::kName || focus_.item == Item::kInvitation || focus_.item == Item::kMessage;
}

std::optional<LaunchScreen::Action> LaunchScreen::press(Choice choice) {
    switch (choice.item) {
    case Item::kPage:
        show(static_cast<Page>(choice.index));
        return std::nullopt;
    case Item::kAircraft:
        plan_.aircraft_id = aircraft_.at(choice.index).id;
        if (const auto& carriage = aircraft::carriage_of(plan_.aircraft_id);
            &carriage != &plan_.loadout.carriage()) {
            plan_.loadout = aircraft::loadout_presets(carriage).front().loadout;
        }
        leave_carrier_if_needed();
        return std::nullopt;
    case Item::kPreset:
        plan_.loadout = aircraft::loadout_presets(plan_.loadout.carriage())[choice.index].loadout;
        return std::nullopt;
    case Item::kFly:
        return ready() ? std::optional(Action::kFly) : std::nullopt;
    case Item::kQuit:
        return Action::kQuit;
    case Item::kTeam:
        team_ = static_cast<net::Team>(choice.index);
        go_to_team();
        return std::nullopt;
    case Item::kHost:
        return Action::kHost;
    case Item::kJoin:
        return Action::kJoin;
    case Item::kJoinHere:
        nearby_ = choice.index;
        return Action::kJoinHere;
    case Item::kCopy:
        return Action::kCopyInvitation;
    case Item::kLeave:
        return Action::kLeave;
    case Item::kName:
    case Item::kInvitation:
    case Item::kMessage: // A click only takes the focus.
        return std::nullopt;
    case Item::kAirport:
    case Item::kStart:
    case Item::kTime:
    case Item::kStation:
    case Item::kCallsign:
    case Item::kQuality:
    case Item::kVolume:
    case Item::kFullscreen:
    case Item::kVisor:
    case Item::kClouds:
    case Item::kHeadTracking:
        return change(choice, 1);
    }
    return std::nullopt;
}

std::optional<LaunchScreen::Action> LaunchScreen::change(Choice choice, int direction) {
    switch (choice.item) {
    case Item::kAirport:
        select_airport(next(airport_index(), direction, world_->airfields().size()));
        break;
    case Item::kStart:
        // The ship is the last of them, and takes only aircraft that fit its catapults.
        plan_.start = static_cast<StartPlace>(next(static_cast<std::size_t>(plan_.start), direction,
                                                   aircraft().configuration.launch_bar ? 4 : 3));
        chart_changed_ = true;
        break;
    case Item::kTime: {
        if (!online_.leads) {
            break; // It is the host's.
        }
        // From a time that is not in the list, to the next one that is.
        const auto later = std::ranges::upper_bound(kTimes, plan_.local_time, {}, &TimeOfDay::time);
        const auto from = std::ranges::lower_bound(kTimes, plan_.local_time, {}, &TimeOfDay::time);
        const std::size_t index =
            direction > 0 ? static_cast<std::size_t>(later - kTimes.begin()) % kTimes.size()
                          : next(static_cast<std::size_t>(from - kTimes.begin()), -1, kTimes.size());
        plan_.local_time = kTimes.at(index).time;
        break;
    }
    case Item::kStation:
        plan_.loadout.cycle(static_cast<aircraft::Station>(choice.index), direction);
        break;
    case Item::kCallsign: {
        const auto found = std::ranges::find(kCallsigns, logbook_->callsign);
        const std::size_t now =
            found == kCallsigns.end() ? 0 : static_cast<std::size_t>(found - kCallsigns.begin());
        logbook_->callsign = kCallsigns.at(next(now, direction, kCallsigns.size()));
        break;
    }
    case Item::kVolume: {
        // Tenths. After the loudest comes silence, so that a mouse reaches everything too.
        const auto tenths = static_cast<std::size_t>(std::lround(settings_.volume * 10.0));
        settings_.volume = static_cast<double>(next(tenths, direction, 11)) / 10.0;
        return Action::kVolume;
    }
    case Item::kQuality:
        settings_.quality = static_cast<rendering::GraphicsQuality>(
            next(static_cast<std::size_t>(settings_.quality), direction, 3));
        break;
    case Item::kFullscreen:
        settings_.fullscreen = !settings_.fullscreen;
        return Action::kFullscreen;
    case Item::kVisor:
        settings_.tinted_visor = !settings_.tinted_visor;
        break;
    case Item::kClouds:
        settings_.clouds = static_cast<CloudCover>(
            next(static_cast<std::size_t>(settings_.clouds), direction, kCloudCoverNames.size()));
        break;
    case Item::kHeadTracking: {
        const auto gain = static_cast<std::size_t>(std::lround(settings_.head_tracking_gain));
        settings_.head_tracking_gain = static_cast<double>(next(gain, direction, 5));
        break;
    }
    case Item::kPage:
    case Item::kAircraft:
    case Item::kPreset:
    case Item::kQuit:
    case Item::kFly:
    case Item::kName:
    case Item::kTeam:
    case Item::kHost:
    case Item::kInvitation:
    case Item::kJoin:
    case Item::kJoinHere:
    case Item::kCopy:
    case Item::kLeave:
    case Item::kMessage:
        break;
    }
    return std::nullopt;
}

void LaunchScreen::use_map(const input::InputState& input) {
    const glm::vec2 inside = input.pointer_px() - chart_from_;
    const bool over = inside.x >= 0.0F && inside.y >= 0.0F && inside.x < static_cast<float>(chart_size_.x) &&
                      inside.y < static_cast<float>(chart_size_.y);
    if (over && input.clicked()) {
        drag_ = Drag::kMap;
        dragged_px_ = 0.0F;
        if (const auto found = airfield_at(chart_view(), world_->airfields(), inside, 1.8 * capital_)) {
            select_airport(*found);
        } else if (aircraft().configuration.launch_bar &&
                   glm::distance(chart_view().px_from_map(track_.position_km(0.0)), glm::dvec2(inside)) <=
                       1.8 * capital_) {
            plan_.start = StartPlace::kCarrier;
            chart_changed_ = true;
        }
        return;
    }
    if (over && input.wheel() != 0.0F) {
        constexpr double kNearestKm = 40.0;
        const world::MapPositionKm fixed = chart_view().map_from_px(inside);
        const double width =
            std::clamp(chart_width_km_ * std::pow(0.8, input.wheel()), kNearestKm, world::kMapSizeKm.x);
        chart_centre_km_ = fixed + (chart_centre_km_ - fixed) * (width / chart_width_km_);
        chart_width_km_ = width;
        chart_changed_ = true;
    }
    if (drag_ == Drag::kMap) {
        const glm::vec2 moved = input.pointer_px() - pointer_px_;
        dragged_px_ += glm::length(moved);
        if (dragged_px_ > 4.0F && moved != glm::vec2(0.0F)) { // The first pixels may be a shaky click.
            chart_centre_km_ -= glm::dvec2(moved) * chart_view().km_per_px;
            chart_changed_ = true;
        }
    }
    chart_centre_km_ = glm::clamp(chart_centre_km_, glm::dvec2(0.0), world::kMapSizeKm);
}

std::optional<LaunchScreen::Action> LaunchScreen::write(std::string& line, const input::InputState& input) {
    if (focus_.item == Item::kName) {
        std::string letters;
        for (const char each : input.typed()) {
            const auto letter = static_cast<unsigned char>(each);
            if (std::isalnum(letter) != 0 || each == ' ' || each == '-' || each == '\b') {
                letters.push_back(static_cast<char>(std::toupper(letter)));
            }
        }
        type_into(line, letters, kMostNameLetters);
    } else {
        type_into(line, input.typed(), net::kMaxTextBytes);
    }
    if (input.pressed(Key::kEscape)) {
        leave_line();
    } else if (input.pressed(Key::kEnter)) {
        if (focus_.item == Item::kMessage) {
            return message_.empty() ? std::nullopt : std::optional(Action::kSay);
        }
        const bool join = focus_.item == Item::kInvitation;
        leave_line();
        return join ? std::optional(Action::kJoin) : std::nullopt;
    }
    return std::nullopt;
}

void LaunchScreen::leave_line() {
    if (focus_.item == Item::kName) {
        logbook_->callsign = net::cleaned(logbook_->callsign, kMostNameLetters);
        if (logbook_->callsign.empty()) {
            logbook_->callsign = kCallsigns.front();
        }
    }
    focus_ = {Item::kFly, 0};
}

std::optional<LaunchScreen::Action> LaunchScreen::update(const input::InputState& input,
                                                         glm::uvec2 window_px) {
    const Layout at = layout(window_px);
    if (controls_.empty()) {
        describe(at);
    }
    if (relief_.work(kPaintBudget / 2)) {
        chart_changed_ = true;
    }
    photo_.work(kPaintBudget / 2);

    const auto pressed = [&input](std::initializer_list<Key> keys) {
        return std::ranges::any_of(keys, [&input](Key key) { return input.pressed(key); });
    };
    const glm::vec2 pointer = input.pointer_px();
    const auto hovered = std::ranges::find_if(controls_, [&](const Control& each) {
        return pointer.x >= each.from.x && pointer.y >= each.from.y && pointer.x < each.to.x &&
               pointer.y < each.to.y;
    });
    const bool over_control = hovered != controls_.end();
    // A resting mouse does not take the focus back from the keyboard.
    if (over_control && pointer != pointer_px_ && drag_ == Drag::kNone &&
        hovered->choice.item != Item::kPage && hovered->choice.item != Item::kName &&
        hovered->choice.item != Item::kInvitation && hovered->choice.item != Item::kMessage &&
        !wants_text()) {
        focus_ = hovered->choice;
    }
    if (!input.orbit_button()) {
        drag_ = Drag::kNone;
    }
    std::optional<Action> action;
    constexpr std::array<Key, 5> kPageKeys{{Key::k1, Key::k2, Key::k3, Key::k4, Key::k5}};
    std::string* const line = text();
    const auto page_key = std::ranges::find_if(kPageKeys, [&](Key key) { return input.pressed(key); });
    int step = (input.pressed(Key::kDown) ? 1 : 0) - (input.pressed(Key::kUp) ? 1 : 0);
    if (line == nullptr && step == 0) { // Else these are letters.
        step = (input.pressed(Key::kS) ? 1 : 0) - (input.pressed(Key::kW) ? 1 : 0);
    }
    const int turn = (pressed({Key::kRight, Key::kD}) ? 1 : 0) - (pressed({Key::kLeft, Key::kA}) ? 1 : 0);
    if (line != nullptr && step == 0 && !input.clicked()) {
        action = write(*line, input);
    } else if (line == nullptr && page_key != kPageKeys.end()) {
        show(static_cast<Page>(page_key - kPageKeys.begin()));
    } else if (step != 0) {
        std::vector<Choice> choices;
        choices.reserve(controls_.size());
        for (const Control& control : controls_) {
            if (control.choice.item != Item::kPage) {
                choices.push_back(control.choice);
            }
        }
        const auto now = std::ranges::find(choices, focus_);
        const std::size_t index = now == choices.end() ? 0 : static_cast<std::size_t>(now - choices.begin());
        leave_line();
        focus_ = choices.at(next(index, step, choices.size()));
    } else if (turn != 0) {
        action = change(focus_, turn);
    } else if (pressed({Key::kEnter, Key::kSpace})) {
        action = press(focus_);
    } else if (input.clicked() && over_control) {
        const Control control = *hovered;
        leave_line();
        focus_ = control.choice;
        action = pointer.x < control.backwards_until ? change(control.choice, -1) : press(control.choice);
    } else if (page_ == Page::kMission) {
        use_map(input);
    } else if (page_ == Page::kAircraft) {
        const bool free = !over_control && std::ranges::none_of(panels_, [&](const UiPanel& each) {
            const glm::vec2 inside = pointer - glm::vec2(each.left_top_px);
            return !each.elements.empty() && inside.x >= 0.0F && inside.y >= 0.0F &&
                   inside.x < static_cast<float>(each.size_px.x) &&
                   inside.y < static_cast<float>(each.size_px.y);
        });
        if (free && input.clicked()) {
            drag_ = Drag::kModel;
        }
        if (drag_ == Drag::kModel) {
            constexpr double kRadPerPoint = 0.006;
            orbit_.yaw_rad = std::remainder(orbit_.yaw_rad - input.mouse_motion().x * kRadPerPoint,
                                            2.0 * std::numbers::pi);
            // Never into the ground.
            orbit_.pitch_rad =
                std::clamp(orbit_.pitch_rad + input.mouse_motion().y * kRadPerPoint, 0.0, 1.45);
        }
        if (free) {
            orbit_.distance_m = std::clamp(orbit_.distance_m * std::pow(0.9, input.wheel()), 11.0, 60.0);
        }
    }
    pointer_px_ = pointer;
    describe(at);
    return action;
}

} // namespace circuit::game
