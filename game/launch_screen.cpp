#include "game/launch_screen.h"

#include "aircraft/stores.h"
#include "game/flight_rules.h"
#include "game/key_list.h"
#include "game/text_canvas.h"
#include "game/text_entry.h"
#include "game/theme.h"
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
using namespace theme;

// Heights of a capital.
constexpr float kColumns = 92.0F;
constexpr float kRows = 54.0F;
constexpr float kLine = 2.1F;
constexpr float kButton = 2.5F;
constexpr float kInset = 1.2F;  ///< Of words from the edge of a panel.
constexpr float kCorner = 0.4F; ///< Radius of the corners.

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
struct PageName {
    std::string_view name;
    Symbol symbol;
};
constexpr std::array<PageName, 6> kPages{{{"Mission", Symbol::kMap},
                                          {"Aircraft", Symbol::kAircraft},
                                          {"Pilot", Symbol::kPilot},
                                          {"Setup", Symbol::kSetup},
                                          {"Online", Symbol::kFriends},
                                          {"Controls", Symbol::kSetup}}};
constexpr std::size_t kMostNameLetters = 16; ///< Fits beside the pages.

/// The next one of `count` choices, from the last to the first.
std::size_t next(std::size_t index, int direction, std::size_t count) {
    return (index + count + static_cast<std::size_t>(direction + static_cast<int>(count))) % count;
}

/// "WINGMAN" becomes "Wingman", and abbreviations in the middle of a sentence too: for texts without any.
std::string capitalised(std::string_view text) {
    std::string result(text);
    bool first = true;
    for (char& letter : result) {
        const auto code = static_cast<unsigned char>(letter);
        letter = static_cast<char>(first ? std::toupper(code) : std::tolower(code));
        first = false;
    }
    return result;
}

std::string_view name_of(rendering::GraphicsQuality quality) {
    switch (quality) {
    case rendering::GraphicsQuality::kLow:
        return "Low";
    case rendering::GraphicsQuality::kBalanced:
        return "Balanced";
    case rendering::GraphicsQuality::kHigh:
        return "High";
    }
    return "";
}

TextColor color_of(Qualification qualification) {
    switch (qualification) {
    case Qualification::kQ1:
        return kGo;
    case Qualification::kQ2:
        return kAmber;
    case Qualification::kQ3:
        return kRed;
    case Qualification::kNotEvaluated:
        break;
    }
    return kQuiet;
}

std::string hours(double seconds) {
    const auto minutes = static_cast<long>(seconds / 60.0);
    return std::format("{}+{:02}", minutes / 60, minutes % 60);
}

/// "2X GBU-12"
std::string words_for(const aircraft::StoreFit& fit) {
    if (fit.type == nullptr) {
        return "Empty";
    }
    return fit.count > 1 ? std::format("{}x {}", fit.count, fit.type->name) : std::string(fit.type->name);
}

/// Title of a panel, with a rule below it. Returns where the rest begins.
float heading(UiPanel& panel, float capital, std::string_view title, std::string_view remark = {}) {
    const float width = static_cast<float>(panel.size_px.x);
    panel.text({kInset * capital, 1.0F * capital}, 0.95F * capital, title, kText, Weight::kStrong);
    if (!remark.empty()) {
        panel.text_right({width - kInset * capital, 1.1F * capital}, 0.78F * capital, remark, kQuiet);
    }
    const float line = std::round(2.75F * capital);
    panel.fill({kInset * capital, line}, {width - kInset * capital, line + 1.0F}, kRule);
    return 3.2F * capital;
}

/// How much of something there is.
void bar(UiPanel& panel, glm::vec2 from, glm::vec2 to, float part, const TextColor& color) {
    const float radius = (to.y - from.y) / 2.0F;
    panel.fill_round(from, to, radius, kFocus);
    if (part > 0.0F) {
        panel.fill_round(from, {std::max(from.x + (to.x - from.x) * part, from.x + 2.0F * radius), to.y},
                         radius, color);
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
    controls_page_.reset();
    leave_line();
    drag_ = Drag::kNone;
}

std::optional<std::string> LaunchScreen::obstacle() const {
    if (!aircraft().has_model) {
        return "No 3D model yet, cannot be flown";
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
    return found != presets.end() ? std::string(found->name) : "Custom load";
}

// ---------------------------------------------------------------------------------------------- What it
// shows

LaunchScreen::Layout LaunchScreen::layout(glm::uvec2 window_px) {
    const glm::vec2 window(window_px);
    Layout result;
    result.window = window;
    result.capital = std::min(window.x / kColumns, window.y / kRows);
    result.header = std::floor(4.2F * result.capital);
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
    result.fill_round({0.0F, 0.0F}, glm::vec2(result.size_px), kCorner * capital_, glass ? kGlass : kPanel);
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
    const bool lit = focused(choice);
    if (lit) {
        panel.fill_round({0.5F * c, top}, {width - 0.5F * c, bottom}, kCorner * c, kFocus);
    }
    panel.text({kInset * c, middle - 0.45F * c}, 0.9F * c, name, lit ? kText : kQuiet);
    // The value stands at the right, between two marks that take the others.
    const float left = kInset * c + std::max(0.34F * width, print_width_px(name, 0.9F * c) + 1.2F * c);
    const float right = width - kInset * c;
    const TextColor& mark = lit ? kText : kQuiet;
    panel.symbol({left + 0.3F * c, middle}, 0.9F * c, Symbol::kBack, mark);
    panel.symbol({right - 0.3F * c, middle}, 0.9F * c, Symbol::kOnward, mark);
    const float room = right - left - 2.4F * c;
    const float size = 0.95F * c * std::min(1.0F, room / std::max(print_width_px(value, 0.95F * c), 1.0F));
    panel.text_centred({(left + right) / 2.0F, middle}, size, value, kText);
    add_control(panel, choice, {0.5F * c, top}, {width - 0.5F * c, bottom}, left + 1.6F * c);
    return bottom;
}

float LaunchScreen::switch_line(UiPanel& panel, float top, Choice choice, std::string_view name, bool on) {
    const float c = capital_;
    const float width = static_cast<float>(panel.size_px.x);
    const float bottom = top + kLine * c;
    const float middle = (top + bottom) / 2.0F;
    const bool lit = focused(choice);
    if (lit) {
        panel.fill_round({0.5F * c, top}, {width - 0.5F * c, bottom}, kCorner * c, kFocus);
    }
    panel.text({kInset * c, middle - 0.45F * c}, 0.9F * c, name, lit ? kText : kQuiet);
    const glm::vec2 to(width - kInset * c, std::round(middle + 0.62F * c));
    const glm::vec2 from(to.x - 2.5F * c, std::round(middle - 0.62F * c));
    panel.fill_round(from, to, 0.62F * c, on ? kGo : lit ? kRule : kFocus);
    const float knob = 0.42F * c;
    const glm::vec2 at(on ? to.x - 0.64F * c : from.x + 0.64F * c, (from.y + to.y) / 2.0F);
    panel.fill_round(at - knob, at + knob, knob, on ? kInk : kQuiet);
    panel.text_right({from.x - 0.8F * c, middle - 0.45F * c}, 0.9F * c, on ? "On" : "Off", kText);
    add_control(panel, choice, {0.5F * c, top}, {width - 0.5F * c, bottom}, 0.0F);
    return bottom;
}

void LaunchScreen::describe_header(const Layout& at) {
    const float c = at.capital;
    UiPanel& header = panel({0.0F, 0.0F}, {at.window.x, at.header});
    header.elements.clear();
    header.fill({0.0F, 0.0F}, {at.window.x, at.header}, kPanel);
    header.text({1.6F * c, 1.25F * c}, 1.7F * c, "CIRCUIT", kText, Weight::kStrong);
    float left = 13.0F * c;
    for (std::size_t i = 0; i < kPages.size(); ++i) {
        const PageName& page = kPages.at(i);
        const bool chosen = static_cast<std::size_t>(page_) == i;
        const bool lit = focused({Item::kPage, i});
        const std::string key = std::to_string(i + 1);
        const float words = print_width_px(page.name, 1.05F * c, Weight::kStrong);
        const float right = left + words + 5.6F * c;
        if (lit && !chosen) {
            header.fill({left, 0.0F}, {right, at.header}, kField);
        }
        const TextColor& color = chosen || lit ? kText : kQuiet;
        header.symbol({left + 1.8F * c, 0.5F * at.header}, 1.5F * c, page.symbol, color);
        header.text({left + 3.1F * c, 0.5F * at.header - 0.52F * c}, 1.05F * c, page.name, color,
                    Weight::kStrong);
        header.text({left + words + 3.6F * c, 0.5F * at.header - 0.52F * c}, 0.7F * c, key, kQuiet);
        if (chosen) {
            header.fill({left + 1.0F * c, at.header - 0.28F * c}, {right - 1.0F * c, at.header}, kText);
        }
        add_control(header, {Item::kPage, i}, {left, 0.0F}, {right, at.header}, 0.0F);
        left = right;
    }
    const Qualification grade = qualification(*logbook_);
    const float right = at.window.x - 1.6F * c;
    const float words = print_width_px(name_of(grade), 0.95F * c, Weight::kStrong);
    const glm::vec2 badge_from(right - words - 1.4F * c, 0.5F * at.header - 1.0F * c);
    header.fill_round(badge_from, {right, 0.5F * at.header + 1.0F * c}, kCorner * c, kField);
    header.text({badge_from.x + 0.7F * c, 0.5F * at.header - 0.48F * c}, 0.95F * c, name_of(grade),
                color_of(grade), Weight::kStrong);
    header.text_right({badge_from.x - 0.8F * c, 0.5F * at.header - 1.15F * c}, 0.95F * c, logbook_->callsign,
                      kText, Weight::kStrong);
    header.text_right({badge_from.x - 0.8F * c, 0.5F * at.header + 0.35F * c}, 0.78F * c,
                      capitalised(pilot_level(*logbook_).name), kQuiet);
}

void LaunchScreen::describe_footer(const Layout& at) {
    const float c = at.capital;
    UiPanel& footer = panel({0.0F, at.footer}, at.window);
    footer.elements.clear();
    footer.fill({0.0F, 0.0F}, glm::vec2(footer.size_px), kPanel);
    const auto problem = obstacle();
    const double pounds = aircraft::takeoff_mass_kg(aircraft().configuration, plan_.loadout) * kPoundsPerKg;
    footer.text({1.6F * c, 1.1F * c}, 1.15F * c,
                aircraft().has_model
                    ? std::format("{}   {}   GW {:.0f} LB{}", aircraft().name, load_name(), pounds,
                                  plan_.loadout.carriage().category_three == 0 ? ""
                                  : plan_.loadout.category_three()             ? "   CAT III"
                                                                               : "   CAT I")
                    : aircraft().name,
                kText, Weight::kStrong);
    footer.text({1.6F * c, 3.2F * c}, 0.9F * c,
                std::format("{}   {}   RWY {}   {}   {}", plan_.airport.ident, plan_.airport.name,
                            world::runway_designator(plan_.airport), words_for(plan_.start),
                            name_of_time(plan_.local_time)),
                kQuiet);
    const glm::vec2 from(at.window.x - 16.0F * c, 0.8F * c);
    const glm::vec2 to(at.window.x - 1.6F * c, 4.6F * c);
    const bool lit = focused({Item::kFly, 0});
    footer.fill_round(from, to, kCorner * c, problem ? kField : lit ? kGoFocus : kGo);
    const glm::vec2 middle = (from + to) / 2.0F;
    const TextColor& ink = problem ? kQuiet : kInk;
    footer.symbol({middle.x - 2.7F * c, middle.y}, 1.6F * c, Symbol::kTakeOff, ink);
    footer.text_centred({middle.x + 0.9F * c, middle.y}, 1.6F * c, "FLY", ink, Weight::kStrong);
    if (problem) {
        const float left = from.x - 1.2F * c - print_width_px(*problem, 0.9F * c);
        footer.text({left, 2.3F * c}, 0.9F * c, *problem, kRed);
        footer.symbol({left - 1.2F * c, 2.7F * c}, 1.5F * c, Symbol::kWarning, kRed);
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
    const glm::vec2 inset(0.5F * c, 2.6F * c);
    map.text({kInset * c, 0.8F * c}, 0.95F * c, "Area of operations", kText, Weight::kStrong);
    map.text_right({static_cast<float>(map.size_px.x) - kInset * c, 0.9F * c}, 0.78F * c,
                   "Click a field, drag, zoom with the wheel", kQuiet);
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
    const float bottom_height = 18.4F * c;
    const float bottom = at.footer - gap - bottom_height;
    UiPanel& view = panel({split + gap, at.header + gap}, {at.window.x - gap, bottom - gap});
    const glm::vec2 photo_from = glm::floor(glm::vec2(0.5F * c, 2.6F * c));
    photo_.request(field,
                   glm::uvec2(glm::max(glm::vec2(view.size_px) - photo_from - 0.5F * c, glm::vec2(8.0F))));
    view.text({kInset * c, 0.8F * c}, 0.95F * c, field.name, kText, Weight::kStrong);
    const Side side = side_of(field);
    view.text_right({static_cast<float>(view.size_px.x) - kInset * c, 0.85F * c}, 0.85F * c,
                    capitalised(name_of(side)),
                    side == Side::kBlue  ? team_color(net::Team::kBlue)
                    : side == Side::kRed ? team_color(net::Team::kRed)
                                         : kGo);
    if (const auto photo = photo_.image()) {
        view.picture(photo_from, photo);
    } else {
        view.text_centred(glm::vec2(view.size_px) / 2.0F, 0.9F * c, "Imagery loading", kQuiet);
    }

    UiPanel& facts = panel({split + gap, bottom}, {at.window.x - gap, at.footer - gap});
    float top = 0.5F * c;
    top = choice_line(facts, top, {Item::kAirport, 0}, "Airfield",
                      std::format("{}  {}", field.ident, field.name));
    top = choice_line(facts, top, {Item::kStart, 0}, "Start", words_for(plan_.start));
    top = choice_line(facts, top, {Item::kTime, 0}, "Local time",
                      name_of_time(plan_.local_time) + (online_.leads ? "" : ", as the host"));
    top += 0.6F * c;
    facts.fill({kInset * c, std::round(top)},
               {static_cast<float>(facts.size_px.x) - kInset * c, std::round(top) + 1.0F}, kRule);
    top += 0.9F * c;
    const auto row = [&](std::string_view name, const std::string& text) {
        facts.text({kInset * c, top}, 0.85F * c, name, kQuiet);
        facts.text({9.5F * c, top}, 0.85F * c, text, kText);
        top += 1.72F * c;
    };
    row("Position", position_text(field.centre_km));
    row("Elevation", std::format("{:.0f} ft MSL", field.elevation_m * kFeetPerMetre));
    row("Runway", std::format("{}/{}   {:.0f} x {:.0f} ft", world::runway_designator(field),
                              world::runway_designator(field, true), field.length_m * kFeetPerMetre,
                              field.runway_width_m() * kFeetPerMetre));
    row("Parking", std::format("{} stands", field.stands));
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
        row("Opposing", std::format("{} {}   {:03.0f}T/{:.0f} NM", threat->ident, threat->name,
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
            left.fill_round(from, to, kCorner * c, focused(choice) ? kFocus : kField);
        }
        if (chosen) {
            left.fill_round({from.x + 0.3F * c, from.y + 0.45F * c}, {from.x + 0.55F * c, to.y - 0.45F * c},
                            0.12F * c, kText);
        }
        left.text({1.6F * c, top + (kLine - 0.92F) / 2.0F * c}, 0.92F * c, name, color,
                  chosen ? Weight::kStrong : Weight::kRegular);
        add_control(left, choice, from, to, 0.0F);
        top += kLine * c;
    };
    top = heading(left, c, "Aircraft");
    for (std::size_t i = 0; i < aircraft_.size(); ++i) {
        option({Item::kAircraft, i}, aircraft_[i].name, aircraft_[i].id == plan_.aircraft_id,
               aircraft_[i].has_model ? kText : kQuiet);
    }
    const float width = left_width - 2.0F * c;
    if (!aircraft().has_model) {
        top += c;
        for (const std::string& line :
             wrapped_print("This aircraft has no 3D model yet, so it cannot be flown", 0.85F * c, width)) {
            left.text({kInset * c, top}, 0.85F * c, line, kAmber);
            top += 1.4F * c;
        }
        return;
    }
    top += 1.0F * c;
    left.text({kInset * c, top}, 0.95F * c, "Mission load", kText, Weight::kStrong);
    top += 1.9F * c;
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
    for (const std::string& line : wrapped_print(purpose, 0.82F * c, width)) {
        left.text({kInset * c, top}, 0.82F * c, line, kQuiet);
        top += 1.35F * c;
    }

    UiPanel& right =
        panel({at.window.x - 26.0F * c, at.header + gap}, {at.window.x - gap, at.footer - gap}, true);
    const float right_width = static_cast<float>(right.size_px.x);
    top = heading(right, c, "Stores",
                  plan_.aircraft_id == "f16c" ? "Left wing tip is 1" : "From left to right") -
          0.2F * c;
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
        right.text({kInset * c, top}, 0.85F * c, name, kQuiet);
        right.text_right({right_width - kInset * c, top}, 0.85F * c, text, color);
        top += 1.5F * c;
    };
    row("Gross weight", std::format("{:.0f} lb", gross_kg * kPoundsPerKg), gross_kg > most_kg ? kRed : kText);
    bar(right, {kInset * c, top - 0.15F * c}, {right_width - kInset * c, top + 0.25F * c},
        static_cast<float>(std::min(gross_kg / most_kg, 1.0)), gross_kg > most_kg ? kRed : kGo);
    top += 0.85F * c;
    row("Max takeoff", std::format("{:.0f} lb", most_kg * kPoundsPerKg));
    row("External fuel", std::format("{:.0f} lb", load.fuel_kg() * kPoundsPerKg));
    if (load.carriage().category_three != 0) {
        row("Stores config", load.category_three() ? "CAT III" : "CAT I",
            load.category_three() ? kAmber : kGo);
    }
    top += 0.3F * c;
    for (const aircraft::LoadoutRemark& remark : aircraft::remarks(aircraft().configuration, load)) {
        for (const std::string& line :
             wrapped_print(remark.text, 0.8F * c, right_width - 2.0F * kInset * c)) {
            right.text({kInset * c, top}, 0.8F * c, line, remark.forbidden ? kRed : kAmber);
            top += 1.25F * c;
        }
    }
    const float middle =
        (static_cast<float>(left.left_top_px.x) + left_width + static_cast<float>(right.left_top_px.x)) /
        2.0F;
    UiPanel& hint =
        panel({middle - 11.0F * c, at.footer - gap - 2.0F * c}, {middle + 11.0F * c, at.footer - gap}, true);
    hint.text_centred(glm::vec2(hint.size_px) / 2.0F, 0.82F * c, "Drag to turn, wheel to come closer",
                      kQuiet);
}

void LaunchScreen::describe_pilot(const Layout& at) {
    const float c = at.capital;
    const float gap = 0.6F * c;
    const float split = std::floor(at.window.x * 0.47F);
    const Logbook& book = *logbook_;
    UiPanel& card = panel({gap, at.header + gap}, {split, at.footer - gap});
    const float width = static_cast<float>(card.size_px.x);
    float top = choice_line(card, heading(card, c, "Pilot"), {Item::kCallsign, 0}, "Callsign", book.callsign);
    top += 1.4F * c;
    const Qualification grade = qualification(book);
    card.text({kInset * c, top}, 3.2F * c, name_of(grade), color_of(grade), Weight::kStrong);
    card.text({12.0F * c, top + 0.3F * c}, 1.0F * c, capitalised(meaning_of(grade)), color_of(grade));
    const auto mean = mean_score(book);
    card.text({12.0F * c, top + 2.1F * c}, 0.85F * c,
              mean ? std::format("Mean of the last {}: {:.0f} of 1000", book.recent.size(), *mean)
                   : "No landings yet",
              kQuiet);
    top += 5.0F * c;
    const auto row = [&](std::string_view name, const std::string& text) {
        card.text({kInset * c, top}, 0.9F * c, name, kQuiet);
        card.text_right({width - kInset * c, top}, 0.9F * c, text, kText);
        top += 1.8F * c;
    };
    row("Level", capitalised(pilot_level(book).name));
    row("Sorties", std::to_string(book.sorties));
    row("Flight time", hours(book.airborne_s));
    row("Landings", std::to_string(book.landings));
    row("Best landing", std::format("{} points", book.best_score));
    row("Aircraft lost", std::to_string(book.crashes));
    top += 1.0F * c;
    if (const PilotLevel* const level = next_level(book)) {
        card.text({kInset * c, top}, 0.95F * c, std::format("Next: {}", capitalised(level->name)), kText,
                  Weight::kStrong);
        top += 2.1F * c;
        const auto progress = [&](std::string_view name, double done, double needed,
                                  const std::string& text) {
            const auto part = static_cast<float>(needed > 0.0 ? std::min(done / needed, 1.0) : 1.0);
            card.text({kInset * c, top}, 0.85F * c, name, kQuiet);
            bar(card, {10.0F * c, top + 0.22F * c}, {width - 10.0F * c, top + 0.62F * c}, part,
                part < 1.0F ? kText : kGo);
            card.text_right({width - kInset * c, top}, 0.85F * c, text, kText);
            top += 1.7F * c;
        };
        progress("Sorties", book.sorties, level->sorties,
                 std::format("{} of {}", book.sorties, level->sorties));
        progress("Landings", book.landings, level->landings,
                 std::format("{} of {}", book.landings, level->landings));
        progress("Time", book.airborne_s, level->hours * 3600.0,
                 std::format("{} of {}", hours(book.airborne_s), hours(level->hours * 3600.0)));
    }

    UiPanel& log = panel({split + gap, at.header + gap}, {at.window.x - gap, at.footer - gap});
    const float log_width = static_cast<float>(log.size_px.x);
    top = heading(log, c, "Last landings") + 0.3F * c;
    const std::array<float, 4> ends{
        {0.40F * log_width, 0.60F * log_width, 0.80F * log_width, log_width - kInset * c}};
    log.text({kInset * c, top}, 0.8F * c, "Field", kQuiet);
    log.text_right({ends[1], top}, 0.8F * c, "Sink ft/min", kQuiet);
    log.text_right({ends[2], top}, 0.8F * c, "Off centre ft", kQuiet);
    log.text_right({ends[3], top}, 0.8F * c, "Points", kQuiet);
    top += 1.8F * c;
    if (book.recent.empty()) {
        log.text({kInset * c, top + 0.4F * c}, 0.95F * c, "Fly a circuit and land to get your first grade",
                 kText);
    }
    for (std::size_t i = book.recent.size(); i-- > 0;) {
        const LogEntry& entry = book.recent[i];
        log.text({kInset * c, top}, 0.95F * c,
                 entry.wire ? std::format("{} {}", entry.airport,
                                          capitalised(name_of(grade_pass(*entry.wire, entry.sink_m_s,
                                                                         entry.centreline_offset_m))))
                            : entry.airport,
                 kText);
        if (entry.crashed) {
            log.text_right({ends[2], top}, 0.95F * c, "Aircraft lost", kRed);
        } else {
            log.text_right({ends[1], top}, 0.95F * c,
                           std::format("{:.0f}", entry.sink_m_s * 60.0 * kFeetPerMetre), kText);
            log.text_right({ends[2], top}, 0.95F * c,
                           std::format("{:.0f}", std::abs(entry.centreline_offset_m) * kFeetPerMetre), kText);
        }
        log.text_right({ends[3], top}, 0.95F * c, std::to_string(entry.score), entry.crashed ? kRed : kText,
                       Weight::kStrong);
        top += 1.35F * c;
        log.fill({kInset * c, std::round(top)}, {log_width - kInset * c, std::round(top) + 1.0F}, kRule);
        top += 0.6F * c;
    }
}

void LaunchScreen::describe_setup(const Layout& at) {
    const float c = at.capital;
    const float gap = 0.6F * c;
    const float split = std::floor(at.window.x * 0.47F);
    UiPanel& setup = panel({gap, at.header + gap}, {split, at.footer - gap});
    float top = heading(setup, c, "Setup");
    top = choice_line(setup, top, {Item::kQuality, 0}, "Graphics", name_of(settings_.quality)) + 0.2F * c;
    top = choice_line(setup, top, {Item::kVolume, 0}, "Sound",
                      settings_.volume > 0.0 ? std::format("{:.0f}%", settings_.volume * 100.0) : "Off") +
          0.2F * c;
    top = switch_line(setup, top, {Item::kFullscreen, 0}, "Fullscreen", settings_.fullscreen) + 0.2F * c;
    top = choice_line(setup, top, {Item::kVisor, 0}, "Visor", settings_.tinted_visor ? "Tinted" : "Clear") +
          0.2F * c;
    top = choice_line(setup, top, {Item::kClouds, 0}, "Clouds", capitalised(name_of(settings_.clouds))) +
          0.2F * c;
    if (!microphones_.empty()) {
        const bool there = std::ranges::find(microphones_, settings_.microphone) != microphones_.end();
        // Our letters have no curly apostrophes, which names of headphones often do.
        const std::string name = there ? net::cleaned(settings_.microphone, 24) : "System's choice";
        top = choice_line(setup, top, {Item::kMicrophone, 0}, "Microphone", name) + 0.2F * c;
    }
    const auto paragraph = [&](std::string_view text) {
        for (const std::string& line :
             wrapped_print(text, 0.82F * c, static_cast<float>(setup.size_px.x) - 2.0F * kInset * c)) {
            setup.text({kInset * c, top}, 0.82F * c, line, kQuiet);
            top += 1.45F * c;
        }
    };
    if (!head_status_.empty()) {
        const double gain = settings_.head_tracking_gain;
        top = choice_line(setup, top, {Item::kHeadTracking, 0}, "Headphones turn head",
                          gain > 0.0 ? std::format("{:.0f}x", gain) : "Off") +
              0.5F * c;
        paragraph(capitalised(head_status_));
    }
    top += 0.8F * c;
    paragraph("Graphics and clouds apply to the next flight. Low and clear are the fastest.");
    button(setup, top + 0.8F * c, {Item::kQuit, 0}, "Quit Circuit", false, Symbol::kLeave);

    UiPanel& keys = panel({split + gap, at.header + gap}, {at.window.x - gap, at.footer - gap});
    top = heading(keys, c, "Keys in flight") + 0.1F * c;
    const auto list = key_list(settings_.controls);
    const auto count = static_cast<float>(list.size());
    const float step = std::min(1.85F * c, (static_cast<float>(keys.size_px.y) - top - 0.6F * c) / count);
    for (const auto& [key, meaning] : list) {
        const glm::vec2 from(kInset * c, top);
        const glm::vec2 to(from.x + print_width_px(key, 0.78F * c, Weight::kStrong) + 1.0F * c,
                           top + step - 0.28F * c);
        keys.fill_round(from, to, 0.25F * c, kField);
        keys.text_centred((from + to) / 2.0F, 0.78F * c, key, kText, Weight::kStrong);
        keys.text({13.0F * c, (from.y + to.y) / 2.0F - 0.44F * c}, 0.88F * c, meaning, kQuiet);
        top += step;
    }
}

float LaunchScreen::text_line(UiPanel& panel, float top, Item item, std::string_view name,
                              std::string_view text, std::string_view hint) {
    const float c = capital_;
    const Choice choice{item, 0};
    const bool lit = focused(choice);
    const glm::vec2 from(0.5F * c, top);
    const glm::vec2 to(static_cast<float>(panel.size_px.x) - 0.5F * c, top + kButton * c);
    const float line = top + (kButton - 0.92F) / 2.0F * c;
    panel.text({kInset * c, line}, 0.9F * c, name, kQuiet);
    const glm::vec2 field(kInset * c + std::max(7.5F * c, print_width_px(name, 0.9F * c) + c), from.y);
    panel.fill_round(field, to, kCorner * c, lit ? kFocus : kField);
    // The end of a long one, where the writing goes on.
    std::string shown(text);
    while (shown.size() > 1 && print_width_px(shown, 0.95F * c) > to.x - field.x - 1.8F * c) {
        shown.erase(0, 1);
    }
    if (shown.empty() && !lit) {
        panel.text({field.x + 0.8F * c, line}, 0.95F * c, hint, kQuiet);
    } else {
        panel.text({field.x + 0.8F * c, line}, 0.95F * c, shown, kText);
    }
    if (lit) {
        const float end = std::round(field.x + 0.9F * c + print_width_px(shown, 0.95F * c));
        panel.fill({end, top + 0.5F * c}, {end + std::max(1.0F, std::round(0.1F * c)), to.y - 0.5F * c},
                   kText);
    }
    add_control(panel, choice, from, to, 0.0F);
    return to.y + 0.4F * c;
}

float LaunchScreen::button(UiPanel& panel, float top, Choice choice, std::string_view name, bool primary,
                           std::optional<Symbol> symbol) {
    const float c = capital_;
    const glm::vec2 from(0.5F * c, top);
    const glm::vec2 to(static_cast<float>(panel.size_px.x) - 0.5F * c, top + kButton * c);
    const bool lit = focused(choice);
    panel.fill_round(from, to, kCorner * c, primary ? lit ? kGoFocus : kGo : lit ? kFocus : kField);
    const TextColor& ink = primary ? kInk : kText;
    const glm::vec2 middle = (from + to) / 2.0F;
    const float words = print_width_px(name, 1.0F * c, Weight::kStrong);
    const float room = symbol ? 2.0F * c : 0.0F;
    if (symbol) {
        panel.symbol({middle.x - words / 2.0F - 0.25F * c, middle.y}, 1.25F * c, *symbol, ink);
    }
    panel.text({middle.x + (room - words) / 2.0F, middle.y - 0.5F * c}, 1.0F * c, name, ink, Weight::kStrong);
    add_control(panel, choice, from, to, 0.0F);
    return to.y + 0.4F * c;
}

void LaunchScreen::describe_controls(const Layout& at) {
    const float gap = 0.6F * at.capital;
    UiPanel& room = panel({gap, at.header + gap}, {at.window.x - gap, at.footer - gap});
    UiPanel list = controls_page_.panel(room.left_top_px, room.size_px, at.capital, settings_.controls);
    room.elements.insert(room.elements.end(), std::make_move_iterator(list.elements.begin()),
                         std::make_move_iterator(list.elements.end()));
}

void LaunchScreen::describe_online(const Layout& at) {
    const float c = at.capital;
    const float gap = 0.6F * c;
    const float split = std::floor(at.window.x * 0.47F);
    UiPanel& left = panel({gap, at.header + gap}, {split, at.footer - gap});
    const float width = static_cast<float>(left.size_px.x);
    float top = text_line(left, heading(left, c, "Fly with friends") + 0.2F * c, Item::kName, "Callsign",
                          logbook_->callsign);
    for (std::size_t i = 0; i < 2; ++i) {
        const auto team = static_cast<net::Team>(i);
        const Choice choice{Item::kTeam, i};
        const bool chosen = team == team_;
        const float half = (width - 1.4F * c) / 2.0F;
        const glm::vec2 from(0.5F * c + static_cast<float>(i) * (half + 0.4F * c), top);
        const glm::vec2 to(from.x + half, top + 3.2F * c);
        const TextColor& color = chosen ? team_color(team) : focused(choice) ? kFocus : kField;
        left.fill_round(from, to, kCorner * c, color);
        const std::string_view name = i == 0 ? "Blue team" : "Red team";
        const glm::vec2 middle = (from + to) / 2.0F;
        const TextColor& ink = chosen ? kInk : kQuiet;
        left.text_centred(middle, 1.1F * c, name, ink, Weight::kStrong);
        if (chosen) {
            const float words = print_width_px(name, 1.1F * c, Weight::kStrong);
            left.symbol({middle.x - words / 2.0F - 1.3F * c, middle.y}, 1.2F * c, Symbol::kReady, ink);
        }
        add_control(left, choice, from, to, 0.0F);
    }
    top += 4.4F * c;
    describe_invitation(left, top);

    UiPanel& right = panel({split + gap, at.header + gap}, {at.window.x - gap, at.footer - gap});
    const glm::vec2 size(right.size_px);
    if (!online_.joined) {
        float line = heading(right, c, "How it works") + 0.5F * c;
        constexpr std::array<std::string_view, 3> kSteps{
            {"One of you hosts a game and copies the invitation.",
             "Send it to your friends. They paste it here and join.",
             "Choose a team, an aircraft and a field, and press Fly."}};
        for (std::size_t i = 0; i < kSteps.size(); ++i) {
            const glm::vec2 middle(kInset * c + 1.1F * c, line + 0.5F * c);
            right.fill_round(middle - 1.1F * c, middle + 1.1F * c, 1.1F * c, kField);
            right.text_centred(middle, 0.95F * c, std::to_string(i + 1), kText, Weight::kStrong);
            for (const std::string& part : wrapped_print(kSteps.at(i), 0.95F * c, size.x - 5.6F * c)) {
                right.text({4.4F * c, line}, 0.95F * c, part, kText);
                line += 1.6F * c;
            }
            line += 1.5F * c;
        }
        for (const std::string_view text :
             {"Friends in the same network see the game in the list, without an invitation.",
              "The invitation holds the address of the host. Give it to friends only."}) {
            for (const std::string& part : wrapped_print(text, 0.85F * c, size.x - 2.0F * kInset * c)) {
                right.text({kInset * c, line}, 0.85F * c, part, kQuiet);
                line += 1.5F * c;
            }
            line += 0.7F * c;
        }
        return;
    }
    const float teams_end = describe_teams(right, online_.roster, online_.own_id, 1.0F * c, c);
    const float field = size.y - 3.0F * c;
    text_line(right, field, Item::kMessage, "Message", message_, "Write to everybody");
    // The last messages, upwards from the line to write into.
    std::vector<std::pair<std::string, TextColor>> lines;
    for (const Multiplayer::News& each : online_.news) {
        for (std::string& part : wrapped_print(each.text, 0.9F * c, size.x - 2.0F * kInset * c)) {
            lines.emplace_back(std::move(part),
                               each.kind == net::Event::Kind::kToAll || each.kind == net::Event::Kind::kToTeam
                                   ? team_color(each.team)
                                   : kQuiet);
        }
    }
    constexpr std::size_t kMostLines = 7;
    float line = field - 1.8F * c;
    for (std::size_t i = 0; i < std::min(lines.size(), kMostLines) && line > teams_end; ++i) {
        const auto& [text, color] = lines[lines.size() - 1 - i];
        right.text({kInset * c, line}, 0.9F * c, text, color);
        line -= 1.6F * c;
    }
}

void LaunchScreen::describe_invitation(UiPanel& left, float top) {
    const float c = capital_;
    const float width = static_cast<float>(left.size_px.x);
    const auto paragraph = [&](std::string_view text, const TextColor& color) {
        for (const std::string& line : wrapped_print(text, 0.88F * c, width - 2.0F * kInset * c)) {
            left.text({kInset * c, top}, 0.88F * c, line, color);
            top += 1.5F * c;
        }
        top += 0.6F * c;
    };
    if (!online_.status.empty()) {
        paragraph(online_.status, online_.trouble ? kAmber : online_.joined ? kGo : kText);
    }
    if (!online_.active) {
        top = button(left, top, {Item::kHost, 0}, "Host a game", true) + 0.8F * c;
        top = text_line(left, top, Item::kInvitation, "Invitation", invitation_, "Paste it here");
        top = button(left, top, {Item::kJoin, 0}, "Join with the invitation") + 0.8F * c;
        left.text({kInset * c, top}, 0.95F * c, "Games in this network", kText, Weight::kStrong);
        top += 1.9F * c;
        if (online_.nearby.empty()) {
            paragraph("None so far", kQuiet);
        }
        constexpr std::size_t kMostShown = 4;
        for (std::size_t i = 0; i < std::min(online_.nearby.size(), kMostShown); ++i) {
            top = button(left, top, {Item::kJoinHere, i}, online_.nearby[i]);
        }
        return;
    }
    if (!online_.code.empty()) {
        left.text({kInset * c, top}, 0.95F * c, "Invitation", kText, Weight::kStrong);
        top += 1.9F * c;
        for (const std::string& line :
             wrapped_print(online_.code, 1.25F * c, width - 2.0F * kInset * c, Weight::kStrong)) {
            left.text({kInset * c, top}, 1.25F * c, line, kText, Weight::kStrong);
            top += 2.1F * c;
        }
        top =
            button(left, top + 0.3F * c, {Item::kCopy, 0}, "Copy invitation", true, Symbol::kCopy) + 0.4F * c;
        paragraph("Send it to your friends. They paste it on this page and join.", kQuiet);
        if (!online_.reach.empty()) {
            paragraph(online_.reach, kQuiet);
        }
    }
    button(left, top, {Item::kLeave, 0}, "Leave the game", false, Symbol::kLeave);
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
    case Page::kControls:
        describe_controls(at);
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
    case Item::kMicrophone:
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
    case Item::kMicrophone: {
        // The system's choice, and then each of them.
        const auto found = std::ranges::find(microphones_, settings_.microphone);
        const std::size_t now =
            found == microphones_.end() ? 0 : static_cast<std::size_t>(found - microphones_.begin()) + 1;
        const std::size_t then = next(now, direction, microphones_.size() + 1);
        settings_.microphone = then == 0 ? std::string() : microphones_[then - 1];
        break;
    }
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
    constexpr std::array<Key, 6> kPageKeys{{Key::k1, Key::k2, Key::k3, Key::k4, Key::k5, Key::k6}};
    std::string* const line = text();
    const auto page_key = std::ranges::find_if(kPageKeys, [&](Key key) { return input.pressed(key); });
    int step = (input.pressed(Key::kDown) ? 1 : 0) - (input.pressed(Key::kUp) ? 1 : 0);
    if (line == nullptr && step == 0) { // Else these are letters.
        step = (input.pressed(Key::kS) ? 1 : 0) - (input.pressed(Key::kW) ? 1 : 0);
    }
    const int turn = (pressed({Key::kRight, Key::kD}) ? 1 : 0) - (pressed({Key::kLeft, Key::kA}) ? 1 : 0);
    const int page_step =
        (input.pressed(Key::kRightBracket) ? 1 : 0) - (input.pressed(Key::kLeftBracket) ? 1 : 0);
    const bool on_controls = page_ == Page::kControls && !(input.clicked() && over_control);
    if (on_controls && (controls_page_.listening() || (page_step == 0 && page_key == kPageKeys.end()))) {
        controls_page_.update(input, settings_.controls);
    } else if (line == nullptr && page_step != 0) {
        show(static_cast<Page>(next(static_cast<std::size_t>(page_), page_step, kPages.size())));
    } else if (line != nullptr && step == 0 && !input.clicked()) {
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
