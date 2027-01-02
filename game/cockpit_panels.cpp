#include "game/cockpit_panels.h"

#include "game/cockpit_design.h"
#include "game/cockpit_paint.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <string>
#include <vector>

namespace circuit::game {
namespace {

constexpr double kMm = 0.001;
constexpr double kPlateM = 0.002;
constexpr double kLetterM = 0.00025; ///< Lettering lies this far above its ground.

using Marks12 = std::array<Mark, 9>;
constexpr Marks12 kAirspeedMarks = {{{0.0, 0.0},
                                     {100.0, 41.0},
                                     {150.0, 90.0},
                                     {200.0, 137.0},
                                     {300.0, 191.0},
                                     {400.0, 230.0},
                                     {500.0, 261.0},
                                     {600.0, 287.0},
                                     {800.0, 333.0}}};
constexpr std::array<Mark, 11> kAltimeterMarks = {{{0.0, 0.0},
                                                   {100.0, 36.0},
                                                   {200.0, 72.0},
                                                   {300.0, 108.0},
                                                   {400.0, 144.0},
                                                   {500.0, 180.0},
                                                   {600.0, 216.0},
                                                   {700.0, 252.0},
                                                   {800.0, 288.0},
                                                   {900.0, 324.0},
                                                   {1000.0, 360.0}}};
constexpr std::array<Mark, 6> kOilMarks = {
    {{0.0, 115.0}, {20.0, 178.0}, {40.0, 241.0}, {60.0, 303.0}, {80.0, 367.0}, {100.0, 426.0}}};
constexpr std::array<Mark, 6> kNozzleMarks = {
    {{0.0, 61.0}, {20.0, 110.0}, {40.0, 153.0}, {60.0, 207.0}, {80.0, 251.0}, {100.0, 308.0}}};
constexpr std::array<Mark, 9> kRpmMarks = {{{0.0, 0.0},
                                            {20.0, 32.0},
                                            {40.0, 69.0},
                                            {60.0, 107.0},
                                            {70.0, 145.0},
                                            {80.0, 180.0},
                                            {90.0, 223.0},
                                            {100.0, 274.0},
                                            {110.0, 322.0}}};
constexpr std::array<Mark, 11> kTemperatureMarks = {{{200.0, 111.0},
                                                     {300.0, 130.0},
                                                     {400.0, 153.0},
                                                     {500.0, 171.0},
                                                     {600.0, 191.0},
                                                     {700.0, 211.0},
                                                     {800.0, 268.0},
                                                     {900.0, 328.0},
                                                     {1000.0, 385.0},
                                                     {1100.0, 408.0},
                                                     {1200.0, 430.0}}};
constexpr std::array<Mark, 9> kFuelMarks = {{{0.0, 234.0},
                                             {500.0, 264.0},
                                             {1000.0, 295.0},
                                             {1500.0, 324.0},
                                             {2000.0, 353.0},
                                             {2500.0, 386.0},
                                             {3000.0, 413.0},
                                             {3500.0, 443.0},
                                             {4000.0, 476.0}}};
constexpr std::array<Mark, 5> kHydraulicMarks = {
    {{0.0, 113.0}, {1000.0, 190.0}, {2000.0, 271.0}, {3000.0, 353.0}, {4000.0, 436.0}}};
constexpr std::array<Mark, 6> kEpuMarks = {
    {{0.0, 238.0}, {20.0, 287.0}, {40.0, 336.0}, {60.0, 384.0}, {80.0, 433.0}, {100.0, 482.0}}};
constexpr std::array<Mark, 6> kCabinMarks = {{{0.0, 178.0},
                                              {10'000.0, 239.0},
                                              {20'000.0, 305.0},
                                              {30'000.0, 360.0},
                                              {40'000.0, 416.0},
                                              {50'000.0, 482.0}}};
constexpr std::array<Mark, 13> kHourMarks = {{{0.0, 0.0},
                                              {1.0, 30.0},
                                              {2.0, 60.0},
                                              {3.0, 90.0},
                                              {4.0, 120.0},
                                              {5.0, 150.0},
                                              {6.0, 180.0},
                                              {7.0, 210.0},
                                              {8.0, 240.0},
                                              {9.0, 270.0},
                                              {10.0, 300.0},
                                              {11.0, 330.0},
                                              {12.0, 360.0}}};

constexpr std::array kAirspeedNeedle = {CockpitPart::kAirspeedNeedle};
constexpr std::array kAltimeterNeedle = {CockpitPart::kAltimeterNeedle};
constexpr std::array kOilNeedle = {CockpitPart::kOilNeedle};
constexpr std::array kNozzleNeedle = {CockpitPart::kNozzleNeedle};
constexpr std::array kRpmNeedle = {CockpitPart::kRpmNeedle};
constexpr std::array kTemperatureNeedle = {CockpitPart::kTemperatureNeedle};
constexpr std::array kFuelNeedle = {CockpitPart::kFuelNeedle};
constexpr std::array kHydraulicNeedleA = {CockpitPart::kHydraulicNeedleA};
constexpr std::array kHydraulicNeedleB = {CockpitPart::kHydraulicNeedleB};
constexpr std::array kEpuNeedle = {CockpitPart::kEpuFuelNeedle};
constexpr std::array kCabinNeedle = {CockpitPart::kCabinNeedle};
constexpr std::array kHands = {CockpitPart::kHourHand, CockpitPart::kMinuteHand};

const std::array<Dial, 12> kDials = {{
    {Surface::kPedestal, {1995, 1510}, 98, kAirspeedNeedle, kAirspeedMarks, 4, "KNOTS X100", 100.0},
    {Surface::kPedestal, {2235, 1510}, 98, kAltimeterNeedle, kAltimeterMarks, 4, "ALT", 100.0},
    {Surface::kMain, {2840, 1264}, 38, kOilNeedle, kOilMarks, 1, "OIL", 1.0},
    {Surface::kMain, {2853, 1368}, 54, kNozzleNeedle, kNozzleMarks, 1, "NOZ POS", 1.0},
    {Surface::kMain, {2863, 1508}, 66, kRpmNeedle, kRpmMarks, 4, "RPM", 1.0},
    {Surface::kMain, {2905, 1660}, 66, kTemperatureNeedle, kTemperatureMarks, 1, "FTIT", 100.0},
    {Surface::kRightAux, {3118, 1888}, 80, kFuelNeedle, kFuelMarks, 4, "FUEL", 100.0},
    {Surface::kRightAux, {3205, 2117}, 37, kHydraulicNeedleA, kHydraulicMarks, 1, "HYD", 1000.0},
    {Surface::kRightAux, {3266, 2178}, 37, kHydraulicNeedleB, kHydraulicMarks, 1, "HYD", 1000.0},
    {Surface::kRightAux, {3350, 2417}, 70, kEpuNeedle, kEpuMarks, 3, "EPU FUEL", 1.0},
    {Surface::kRightAux, {3187, 2595}, 68, kCabinNeedle, kCabinMarks, 4, "CABIN", 1000.0},
    {Surface::kRightAux, {3385, 2597}, 68, kHands, kHourMarks, 4, "", 1.0},
}};

glm::dvec2 on_circle(double radius, double angle_deg) {
    const double angle = glm::radians(angle_deg);
    return {radius * std::sin(angle), radius * std::cos(angle)};
}

void add_ring(SolidBuilder& solid, double inner, double outer, double height, const Paint& paint) {
    solid.turned(
        std::array<glm::dvec2, 4>{{{outer, 0.0}, {outer * 0.98, height}, {inner, height}, {inner, 0.0005}}},
        paint, 40);
}

void add_dial(SolidBuilder& solid, const Dial& dial) {
    const double radius = from_drawing(dial.radius_px);
    solid.set_frame(
        glm::translate(body_from_surface(dial.surface),
                       glm::dvec3(from_drawing(dial.surface, dial.center_px.x, dial.center_px.y), 0.0)));
    if (dial.surface == Surface::kRightAux && dial.center_px.y > 2500) { // Clock and cabin pressure.
        const double half = 0.0605 / 2.0;
        solid.box({-half, -half, 0.0}, {half, half, kPlateM}, kPlateBlack);
    }
    solid.cylinder({0.0, 0.0}, 0.0, kPlateM + 0.0002, radius, radius, kBlack, 40);
    add_ring(solid, radius * 0.93, radius, 0.007, kDarkMetal);
    const double z = kPlateM + 0.0005;
    const double edge = radius * 0.91;
    const double stroke = std::max(radius * 0.022, 0.0003);
    for (std::size_t i = 0; i < dial.marks.size(); ++i) {
        const Mark& mark = dial.marks[i];
        const bool repeats = i + 1 == dial.marks.size() && mark.angle_deg - dial.marks[0].angle_deg == 360.0;
        solid.line(on_circle(radius * 0.76, mark.angle_deg), on_circle(edge, mark.angle_deg), z, stroke * 1.6,
                   kLettering);
        if (i + 1 < dial.marks.size()) {
            const double step = (dial.marks[i + 1].angle_deg - mark.angle_deg) / (dial.ticks_between + 1);
            for (int tick = 1; tick <= dial.ticks_between; ++tick) {
                const double angle = mark.angle_deg + step * tick;
                solid.line(on_circle(radius * 0.83, angle), on_circle(edge, angle), z, stroke, kLettering);
            }
        }
        const bool hours = dial.surface == Surface::kRightAux && dial.title.empty();
        if (!(hours ? i == 0 : repeats)) {
            const bool speed_zero = dial.title.starts_with("KNOTS") && i == 0;
            if (!speed_zero) {
                solid.text(on_circle(radius * 0.61, mark.angle_deg), z, radius * 0.17,
                           std::format("{:g}", mark.value / dial.label_divisor), kLettering);
            }
        }
    }
    if (!dial.title.empty()) {
        solid.text({0.0, radius * 0.30}, z, radius * 0.12, dial.title, kLettering);
    }
}

void add_square_instrument(SolidBuilder& solid, double half) {
    solid.box({-half, -half, 0.0}, {half, half, kPlateM}, kPlateBlack);
}

void add_attitude_faces(SolidBuilder& solid) {
    for (const bool standby : {false, true}) {
        const Surface surface = standby ? Surface::kMain : Surface::kPedestal;
        const glm::dvec2 center =
            standby ? from_drawing(surface, 2512, 1097) : from_drawing(surface, 2115, 1738);
        solid.set_frame(glm::translate(body_from_surface(surface), glm::dvec3(center, 0.0)));
        const double scale = standby ? 0.78 : 1.0;
        if (standby) {
            add_square_instrument(solid, 0.0605 / 2.0);
        }
        add_ring(solid, 0.0262 * scale, 0.034 * scale, 0.0145 * scale, kDarkGray);
        for (const double angle : {0.0, 30.0, 60.0, 90.0, -30.0, -60.0, -90.0, 10.0, -10.0, 20.0, -20.0}) {
            const double in = std::abs(angle) < 25.0 && angle != 0.0 ? 0.0285 : 0.0270;
            solid.line(on_circle(in * scale, 180.0 + angle), on_circle(0.0325 * scale, 180.0 + angle),
                       0.0148 * scale, 0.0008, kLettering);
        }
        // The aircraft, fixed in front of the ball.
        const double z = 0.0165 * scale;
        for (const double side : {-1.0, 1.0}) {
            solid.box({side * 0.013 * scale - 0.007 * scale, -0.0006, z},
                      {side * 0.013 * scale + 0.007 * scale, 0.0006, z + 0.0006}, kYellow);
        }
        solid.box({-0.0008, -0.0008, z}, {0.0008, 0.0008, z + 0.0006}, kYellow);
    }
}

void add_other_faces(SolidBuilder& solid) {
    // Horizontal situation indicator: the lubber line and the ring around the turning card.
    solid.set_frame(glm::translate(body_from_surface(Surface::kPedestal),
                                   glm::dvec3(from_drawing(Surface::kPedestal, 2115, 2007), 0.0)));
    solid.cylinder({0.0, 0.0}, 0.0, kPlateM + 0.0002, 0.034, 0.034, kBlack, 40);
    add_ring(solid, 0.0315, 0.0345, 0.0075, kDarkGray);
    solid.box({-0.0006, 0.0255, 0.0062}, {0.0006, 0.0325, 0.007}, kWhite);
    // Magnetic compass.
    solid.set_frame(glm::translate(body_from_surface(Surface::kRightAux),
                                   glm::dvec3(from_drawing(Surface::kRightAux, 2932, 1925), 0.0)));
    solid.box({-0.029, -0.022, 0.0}, {0.029, 0.022, 0.012}, kBlack);
    solid.box({-0.029, -0.022, 0.0}, {-0.024, 0.022, 0.026}, kDarkGray);
    solid.box({0.024, -0.022, 0.0}, {0.029, 0.022, 0.026}, kDarkGray);
    solid.box({-0.029, 0.013, 0.0}, {0.029, 0.022, 0.026}, kDarkGray);
    solid.box({-0.029, -0.022, 0.0}, {0.029, -0.013, 0.026}, kDarkGray);
    solid.box({-0.0004, -0.013, 0.0245}, {0.0004, 0.013, 0.0255}, kWhite);

    // Threat warning scope.
    solid.set_frame(glm::translate(body_from_surface(Surface::kMain),
                                   glm::dvec3(from_drawing(Surface::kMain, 1738, 1068), 0.0)));
    const double scope = from_drawing(100.0);
    add_ring(solid, scope, scope * 1.06, 0.004, kDarkGray);
    solid.cylinder({0.0, 0.0}, 0.0, kPlateM + 0.0003, scope, scope, Paint{0.004, 0.020, 0.012, 0.0}, 40);
    const Paint graticule = paint_from(0x9A9A70, 0.15);
    for (const double radius : {0.2, 0.62, 0.98}) {
        for (int i = 0; i < 40; ++i) {
            solid.line(on_circle(scope * radius, i * 9.0), on_circle(scope * radius, (i + 1) * 9.0),
                       kPlateM + 0.0006, 0.0004, graticule);
        }
    }
    for (int i = 0; i < 24; ++i) {
        solid.line(on_circle(scope * (i % 6 == 0 ? 0.2 : 0.84), i * 15.0), on_circle(scope * 0.98, i * 15.0),
                   kPlateM + 0.0006, 0.0004, graticule);
    }

    // Landing gear: guide of the handle, sockets of the three lights.
    solid.set_frame(body_from_surface(Surface::kLeftAux));
    const glm::dvec2 slot_low = from_drawing(Surface::kLeftAux, 1325, 2198);
    const glm::dvec2 slot_high = from_drawing(Surface::kLeftAux, 1351, 2017);
    solid.box({slot_low, 0.0}, {slot_high, 0.0012}, kBlack);
    for (const glm::dvec2& light : {glm::dvec2(1236, 1891), glm::dvec2(1203, 1938), glm::dvec2(1268, 1938)}) {
        solid.cylinder(from_drawing(Surface::kLeftAux, light.x, light.y), 0.0, 0.003, 0.0065, 0.006, kBlack);
    }
    // Alternate gear handle, on the slope at the wall.
    solid.set_frame(glm::translate(body_from_surface(Surface::kLeftAux),
                                   glm::dvec3(from_drawing(Surface::kLeftAux, 785, 2565), 0.0)));
    solid.cylinder({0.0, 0.0}, 0.0, 0.018, 0.004, 0.004, kMetal, 12);
    solid.box({-0.022, -0.006, 0.018}, {0.022, 0.006, 0.028}, kYellow);
    solid.text({0.0, -0.014}, 0.0005, 0.0035, "ALT GEAR", kLettering);
    // Pedal adjustment on the pedestal.
    solid.set_frame(glm::translate(body_from_surface(Surface::kPedestal),
                                   glm::dvec3(from_drawing(Surface::kPedestal, 1964, 2157), 0.0)));
    solid.cylinder({0.0, 0.0}, 0.0, 0.012, 0.003, 0.003, kMetal, 12);
    solid.box({-0.016, -0.005, 0.012}, {0.016, 0.005, 0.019}, kBlack);
    solid.text({0.0, 0.0}, 0.0193, 0.003, "PEDAL ADJ", kLettering);
}

// ---- One item each -------------------------------------------------------------------------------------

std::vector<std::string_view> lines_of(std::string_view text) {
    std::vector<std::string_view> lines;
    while (true) {
        const std::size_t end = text.find('|');
        lines.push_back(text.substr(0, end));
        if (end == std::string_view::npos) {
            return lines;
        }
        text.remove_prefix(end + 1);
    }
}

/// Lines of text that fill at most this space.
void add_legend(SolidBuilder& solid, std::string_view text, double width, double height, double z,
                const Paint& paint) {
    if (text.empty()) {
        return;
    }
    const auto lines = lines_of(text);
    std::size_t longest = 1;
    for (const std::string_view line : lines) {
        longest = std::max(longest, line.size());
    }
    const auto count = static_cast<double>(lines.size());
    const double capital =
        std::min({height * 0.62 / count, width * 1.35 / static_cast<double>(longest), 0.0048});
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const double y = (count / 2.0 - 0.5 - static_cast<double>(i)) * capital * 1.45;
        solid.text({0.0, y}, z, capital, lines[i], paint);
    }
}

void place(SolidBuilder& solid, const glm::dmat4& surface, const CockpitItem& item, double z) {
    solid.set_frame(glm::rotate(glm::translate(surface, glm::dvec3(item.x_mm * kMm, item.y_mm * kMm, z)),
                                glm::radians(item.turn_deg), glm::dvec3(0.0, 0.0, 1.0)));
}

/// The box around a rectangle that the panel under it can carry.
void add_frame(SolidBuilder& solid, double x, double y, double border, double height, const Paint& paint) {
    solid.box({-x - border, -y - border, 0.0}, {-x, y + border, height}, paint);
    solid.box({x, -y - border, 0.0}, {x + border, y + border, height}, paint);
    solid.box({-x, y, 0.0}, {x, y + border, height}, paint);
    solid.box({-x, -y - border, 0.0}, {x, -y, height}, paint);
}

void add_switch(SolidBuilder& solid, const glm::dmat4& surface, const CockpitItem& item, int clicks,
                bool held) {
    place(solid, surface, item, kPlateM);
    const double w = item.width_mm * kMm;
    const double h = item.height_mm * kMm;
    const double x = w / 2.0;
    const double y = h / 2.0;
    const double pressed = held ? 0.0022 : 0.0;
    switch (item.kind) {
    case Kind::kToggle: {
        solid.cylinder({0.0, 0.0}, 0.0, 0.0022, x, x, kKnobGray, 6);
        solid.cylinder({0.0, 0.0}, 0.0022, 0.005, x * 0.68, x * 0.6, kMetal, 14);
        const double lean = glm::radians(20.0) * toggle_position(item, clicks);
        const glm::dvec3 along(0.0, std::sin(lean), std::cos(lean));
        const glm::dvec3 side = glm::normalize(glm::cross(glm::dvec3(1.0, 0.0, 0.0), along));
        const auto lever_ring = [&](double length, double radius) {
            return ring(along * length + glm::dvec3(0.0, 0.0, 0.003), {radius, 0.0, 0.0}, side * -radius, 2.0,
                        12);
        };
        solid.skin({lever_ring(0.0, 0.0021), lever_ring(0.009, 0.0024), lever_ring(0.0145, 0.0034),
                    lever_ring(0.0172, 0.0030), lever_ring(0.0184, 0.0012)},
                   kMetal);
        break;
    }
    case Kind::kKnob: {
        const double height = std::clamp(w * 0.55, 0.009, 0.017);
        if (item.color != 0) {
            const Paint paint = paint_from(item.color);
            const double turned = h / kMm + (clicks + (held ? 0.5 : 0.0)) * 45.0;
            solid.set_frame(glm::rotate(solid.frame(), glm::radians(-turned), glm::dvec3(0.0, 0.0, 1.0)));
            solid.cylinder({0.0, 0.0}, 0.0, height * 0.55, x, x * 0.94, paint, 28);
            solid.skin({ring({0.0, 0.0, height * 0.5}, {x * 0.50, 0.0, 0.0}, {0.0, x * 1.05, 0.0}, 4.0, 24),
                        ring({0.0, 0.0, height * 1.25}, {x * 0.42, 0.0, 0.0}, {0.0, x * 1.02, 0.0}, 4.0, 24),
                        ring({0.0, 0.0, height * 1.35}, {x * 0.32, 0.0, 0.0}, {0.0, x * 0.92, 0.0}, 4.0, 24)},
                       paint);
            solid.line({0.0, x * 0.25}, {0.0, x * 0.92}, height * 1.35 + kLetterM, x * 0.10, kBlack);
            break;
        }
        solid.cylinder({0.0, 0.0}, 0.0, 0.003, x, x, kKnobGray, 28);
        solid.cylinder({0.0, 0.0}, 0.003, height, x * 0.80, x * 0.72, kDarkGray, 28);
        const double turned = h / kMm + (clicks + (held ? 0.5 : 0.0)) * 30.0;
        solid.set_frame(glm::rotate(solid.frame(), glm::radians(-turned), glm::dvec3(0.0, 0.0, 1.0)));
        solid.box({-x * 0.16, -x * 0.68, height}, {x * 0.16, x * 0.70, height + 0.003}, kKnobGray);
        solid.box({-x * 0.045, x * 0.05, height + 0.003}, {x * 0.045, x * 0.70, height + 0.0032}, kLettering);
        solid.box({-x * 0.05, x * 0.80, 0.003}, {x * 0.05, x * 0.99, 0.0033}, kLettering);
        break;
    }
    case Kind::kButton:
        solid.cylinder({0.0, 0.0}, 0.0, 0.003, x * 1.15, x * 1.1, kDarkGray);
        solid.cylinder({0.0, 0.0}, 0.0, 0.0065 - pressed, x * 0.92, x * 0.86, paint_from(item.color));
        break;
    case Kind::kLegendButton:
        solid.cylinder({0.0, 0.0}, 0.0, 0.006 - pressed, x, x * 0.93, kDarkGray);
        add_legend(solid, item.text, w * 0.8, w * 0.8, 0.006 - pressed + kLetterM, kLettering);
        break;
    case Kind::kTouchKey: {
        // A tab that the display draws: nothing stands out of the glass.
        const Paint line = paint_from(0x1B6470, kLampGlow);
        const double slant = y * 0.45;
        const double z = 0.0034;
        solid.face({glm::dvec3(-x, -y, z), {x, -y, z}, {x - slant, y, z}, {-x + slant, y, z}},
                   held ? paint_from(0x1E5A66, kLampGlow) : kBlack);
        solid.line({-x, -y}, {-x + slant, y}, z + kLetterM, 0.00032, line);
        solid.line({-x + slant, y}, {x - slant, y}, z + kLetterM, 0.00032, line);
        solid.line({x - slant, y}, {x, -y}, z + kLetterM, 0.00032, line);
        solid.text({0.0, 0.0}, z + kLetterM, h * 0.42, item.text, paint_from(0x6FD0E0, kLampGlow));
        break;
    }
    case Kind::kGuarded: {
        const Paint cover = item.color == 0 ? kCoverRed : paint_from(item.color);
        // A toggle in the middle, and over it a cover that is hinged above.
        solid.box({-x, -y, 0.0}, {x, y, 0.0014}, kDarkGray);
        solid.cylinder({0.0, 0.0}, 0.0014, 0.0045, x * 0.42, x * 0.36, kMetal, 12);
        solid.rod({{0.0, 0.0, 0.004}, {0.0, -0.002, 0.0135}}, 0.0019, kMetal, 10);
        solid.rod({{-x, y - 0.002, 0.005}, {x, y - 0.002, 0.005}}, 0.0019, kMetal, 10);
        solid.set_frame(glm::rotate(glm::translate(solid.frame(), glm::dvec3(0.0, y - 0.002, 0.005)),
                                    glm::radians(clicks % 2 == 1 ? -95.0 : 0.0), glm::dvec3(1.0, 0.0, 0.0)));
        // Top and both sides: open below, where the finger lifts it.
        const double length = h - 0.001;
        solid.skin({ring({0.0, 0.002, 0.008}, {x * 0.92, 0.0, 0.0}, {0.0, 0.0, 0.0030}, 6.0, 20),
                    ring({0.0, -length * 0.35, 0.0125}, {x * 0.95, 0.0, 0.0}, {0.0, 0.0, 0.0020}, 6.0, 20),
                    ring({0.0, -length * 0.85, 0.0130}, {x * 0.95, 0.0, 0.0}, {0.0, 0.0, 0.0018}, 6.0, 20),
                    ring({0.0, -length, 0.0105}, {x * 0.80, 0.0, 0.0}, {0.0, 0.0, 0.0014}, 6.0, 20)},
                   cover);
        for (const double side : {-1.0, 1.0}) {
            solid.box({side * x * 0.86 - 0.0007, -length * 0.85, -0.0030},
                      {side * x * 0.86 + 0.0007, 0.002, 0.0125}, cover);
        }
        break;
    }
    case Kind::kPaddle: {
        constexpr double kTravelM = 0.030;
        solid.box({-x * 0.36, -y - kTravelM * 0.5, 0.0}, {x * 0.36, y * 0.6, 0.0008}, kBlack);
        solid.set_frame(
            glm::translate(solid.frame(), glm::dvec3(0.0, clicks % 2 == 1 ? -kTravelM : 0.0, 0.0)));
        solid.box({-x * 0.22, -y * 0.2, 0.0}, {x * 0.22, y * 0.2, 0.016}, kMetal);
        const Paint paint = paint_from(item.color);
        solid.skin({ring({0.0, 0.0, 0.014}, {x * 0.94, 0.0, 0.0}, {0.0, y * 0.97, 0.0}, 7.0, 32),
                    ring({0.0, 0.0, 0.016}, {x, 0.0, 0.0}, {0.0, y, 0.0}, 7.0, 32),
                    ring({0.0, 0.0, 0.025}, {x, 0.0, 0.0}, {0.0, y, 0.0}, 7.0, 32),
                    ring({0.0, 0.0, 0.027}, {x * 0.92, 0.0, 0.0}, {0.0, y * 0.96, 0.0}, 7.0, 32)},
                   paint);
        const double step = h * 0.84 / static_cast<double>(item.text.size());
        for (std::size_t i = 0; i < item.text.size(); ++i) {
            const double at = (static_cast<double>(item.text.size()) - 1.0) / 2.0 - static_cast<double>(i);
            solid.text({0.0, at * step}, 0.0272, step * 0.68, item.text.substr(i, 1), kLettering);
        }
        break;
    }
    case Kind::kRocker: {
        solid.box({-x, -y, 0.0}, {x, y, 0.0008}, kBlack);
        solid.set_frame(
            glm::rotate(solid.frame(), glm::radians(held ? 7.0 : 0.0), glm::dvec3(1.0, 0.0, 0.0)));
        solid.box({-x + 0.0005, -y + 0.0005, 0.0004}, {x - 0.0005, y - 0.0005, 0.0042}, kLightGray);
        for (const double up : {-1.0, 1.0}) {
            solid.line({-x * 0.45, up * y * 0.38}, {0.0, up * y * 0.68}, 0.0044, 0.0005, kBlack);
            solid.line({x * 0.45, up * y * 0.38}, {0.0, up * y * 0.68}, 0.0044, 0.0005, kBlack);
        }
        break;
    }
    case Kind::kLegendKey:
        solid.box({-x, -y, 0.0}, {x, y, 0.0045 - pressed}, kKnobGray);
        solid.box({-x + 0.001, -y + 0.001, 0.0045 - pressed}, {x - 0.001, y - 0.001, 0.0055 - pressed},
                  item.color != 0                     ? paint_from(item.color)
                  : item.surface == Surface::kEyebrow ? kKnobGray
                                                      : kDarkGray);
        add_legend(solid, item.text, w - 0.002, h - 0.002, 0.0055 - pressed + kLetterM,
                   item.color != 0 ? kBlack : kLettering);
        break;
    case Kind::kThumbwheel: {
        solid.box({-x - 0.0008, -y, 0.0}, {x + 0.0008, y, 0.0005}, kBlack);
        // A disc on edge, of which a part shows.
        const double radius = y * 1.15;
        const double sunk = radius * 0.62;
        const double turned = (clicks + (held ? 0.5 : 0.0)) * 24.0;
        constexpr int kRidges = 24;
        for (int i = 0; i < kRidges; ++i) {
            const double from = turned + 360.0 * i / kRidges;
            const auto rim = [&](double angle_deg, double r) {
                const double angle = glm::radians(angle_deg);
                return glm::dvec2(r * std::sin(angle), r * std::cos(angle) - sunk);
            };
            const std::array<glm::dvec2, 3> points{rim(from, radius), rim(from + 9.0, radius),
                                                   rim(from + 15.0, radius * 0.96)};
            for (std::size_t k = 0; k + 1 < points.size(); ++k) {
                const glm::dvec2 a = points[k];
                const glm::dvec2 b = points[k + 1];
                if (std::min(a.y, b.y) < 0.0) {
                    continue; // Below the panel.
                }
                solid.face({glm::dvec3(-x, b.x, b.y), {-x, a.x, a.y}, {x, a.x, a.y}, {x, b.x, b.y}},
                           k == 0 ? kKnobGray : kBlack);
            }
        }
        break;
    }
    default:
        break;
    }
}

} // namespace

void add_static_item(SolidBuilder& solid, const glm::dmat4& surface, const CockpitItem& item) {
    place(solid, surface, item, item.kind == Kind::kPlate ? 0.0 : kPlateM);
    const double w = item.width_mm * kMm;
    const double h = item.height_mm * kMm;
    const double x = w / 2.0;
    const double y = h / 2.0;
    switch (item.kind) {
    case Kind::kPlate:
        solid.box({-x + 0.0004, -y + 0.0004, 0.0}, {x - 0.0004, y - 0.0004, kPlateM},
                  item.color > 1 ? painted_sheet(item.color) : kPlateBlack);
        if (item.color != 0) {
            const double inset = std::min({0.0065, x * 0.5, y * 0.5});
            for (const double sx : {-1.0, 1.0}) {
                for (const double sy : {-1.0, 1.0}) {
                    const glm::dvec2 at(sx * (x - inset), sy * (y - inset));
                    solid.cylinder(at, kPlateM, kPlateM + 0.0008, 0.0036, 0.0030, kDarkGray, 10);
                    solid.line(at + glm::dvec2(-0.002, -0.0012), at + glm::dvec2(0.002, 0.0012),
                               kPlateM + 0.001, 0.0006, kBlack);
                }
            }
        }
        break;
    case Kind::kText:
        solid.text({0.0, 0.0}, kLetterM, h, item.text, kLettering);
        break;
    case Kind::kColumnText: {
        const auto count = static_cast<double>(item.text.size());
        for (std::size_t i = 0; i < item.text.size(); ++i) {
            solid.text({0.0, ((count - 1.0) / 2.0 - static_cast<double>(i)) * h * 1.3}, kLetterM, h,
                       item.text.substr(i, 1), kLettering);
        }
        break;
    }
    case Kind::kLamp:
        add_frame(solid, x - 0.0006, y - 0.0006, 0.0010, 0.0022, kDarkGray);
        solid.box({-x, -y, 0.0}, {x, y, 0.0015}, kBlack);
        add_legend(solid, item.text, w, h, 0.0015 + kLetterM, dimmed(paint_from(item.color), 0.22));
        break;
    case Kind::kRoundLamp:
        solid.cylinder({0.0, 0.0}, 0.0, 0.004, x, x * 0.9, kDarkGray);
        solid.cylinder({0.0, 0.0}, 0.004, 0.0045, x * 0.75, x * 0.7, kBlack);
        add_legend(solid, item.text, w * 0.75, w * 0.7, 0.0045 + kLetterM,
                   dimmed(paint_from(item.color), 0.22));
        break;
    case Kind::kWindow:
    case Kind::kCounter:
        add_frame(solid, x, y, item.kind == Kind::kCounter ? 0.0016 : 0.001, 0.0018, kDarkGray);
        solid.box({-x, -y, 0.0}, {x, y, 0.0003}, kBlack);
        if (!item.text.empty()) {
            solid.text({0.0, 0.0}, 0.0003 + kLetterM, h * 0.6, item.text, paint_from(item.color, kLampGlow));
        }
        break;
    case Kind::kHazard: {
        solid.box({-x, -y, 0.0}, {x, y, 0.0008}, kYellow);
        const double pitch = 0.0075;
        const int stripes = static_cast<int>(std::ceil((2.0 * x + h - pitch) / (2.0 * pitch)));
        for (int k = 0; k < stripes; ++k) {
            const double at = -x - h + pitch + 2.0 * pitch * k;
            // One slanting stripe, cut off at the edges.
            std::vector<glm::dvec2> stripe{{at, -y}, {at + pitch, -y}, {at + pitch + h, y}, {at + h, y}};
            for (const double side : {-1.0, 1.0}) {
                std::vector<glm::dvec2> kept;
                for (std::size_t i = 0; i < stripe.size(); ++i) {
                    const glm::dvec2 a = stripe[i];
                    const glm::dvec2 b = stripe[(i + 1) % stripe.size()];
                    const double da = x - side * a.x;
                    const double db = x - side * b.x;
                    if (da >= 0.0) {
                        kept.push_back(a);
                    }
                    if (da * db < 0.0) {
                        kept.push_back(a + (b - a) * (da / (da - db)));
                    }
                }
                stripe = kept;
            }
            if (stripe.size() > 2) {
                solid.plate(stripe, 0.0008, 0.0010, kBlack);
            }
        }
        break;
    }
    case Kind::kWireGuard:
        solid.rod({{-x, 0.0, 0.0},
                   {-x, 0.0, 0.016},
                   {-x * 0.8, 0.0, 0.020},
                   {x * 0.8, 0.0, 0.020},
                   {x, 0.0, 0.016},
                   {x, 0.0, 0.0}},
                  0.0013, kDarkGray, 6);
        break;
    case Kind::kSwitchGuard:
        solid.box({-x, -y, 0.0}, {x, y, 0.0012}, kRed);
        solid.box({-x, -y, 0.0}, {-x + 0.002, y, 0.011}, kRed);
        solid.box({x - 0.002, -y, 0.0}, {x, y, 0.011}, kRed);
        break;
    case Kind::kCard:
        solid.box({-x, -y, 0.0}, {x, y, 0.0004}, kWhite);
        break;
    case Kind::kLever:
        solid.box({-x, -y, 0.006}, {x, y, 0.012}, paint_from(item.color));
        solid.cylinder({0.0, 0.0}, 0.0, 0.006, y * 0.7, y * 0.7, kDarkGray, 12);
        break;
    case Kind::kToggle:
    case Kind::kKnob:
    case Kind::kButton:
    case Kind::kLegendButton:
    case Kind::kLegendKey:
    case Kind::kTouchKey:
    case Kind::kThumbwheel:
    case Kind::kGuarded:
    case Kind::kRocker:
    case Kind::kPaddle:
        break; // In cockpit_switches().
    }
}

glm::dvec2 from_drawing(Surface surface, double x_px, double y_px) {
    const glm::dvec2 origin = [&]() -> glm::dvec2 {
        switch (surface) {
        case Surface::kMain:
        case Surface::kEyebrow:
            return {2118.0, 905.0};
        case Surface::kIcp:
            return {2118.0, 885.0};
        case Surface::kPedestal:
            return {2118.0, 1230.0};
        case Surface::kLeftAux:
            return {1400.0, 2700.0};
        case Surface::kRightAux:
            return {2835.0, 2725.0};
        case Surface::kLeftConsole:
            return {1400.0, 2745.0};
        case Surface::kRightConsole:
            return {2835.0, 2745.0};
        }
        return {0.0, 0.0};
    }();
    return {from_drawing(x_px - origin.x), from_drawing(origin.y - y_px)};
}

std::span<const Dial> dials() {
    return kDials;
}

Ball attitude_ball(bool standby) {
    const Surface surface = standby ? Surface::kMain : Surface::kPedestal;
    const glm::dvec2 center = standby ? from_drawing(surface, 2512, 1097) : from_drawing(surface, 2115, 1738);
    const double radius = standby ? 0.025 : 0.032;
    return {glm::translate(body_from_surface(surface), glm::dvec3(center, -radius * 0.55)), radius};
}

void add_panels(SolidBuilder& solid) {
    // The grey plates that carry the panels of the auxiliary consoles.
    for (const Surface surface : {Surface::kLeftAux, Surface::kRightAux}) {
        const double side = surface == Surface::kLeftAux ? -1.0 : 1.0;
        solid.set_frame(body_from_surface(surface));
        const auto at = [&](double x, double y) { return glm::dvec2(side * x, y); };
        std::vector<glm::dvec2> outline{at(-0.001, 0.0),  at(0.262, 0.004), at(0.244, 0.155),
                                        at(0.200, 0.272), at(0.137, 0.330), at(-0.001, 0.330)};
        if (side < 0.0) {
            std::ranges::reverse(outline);
        }
        solid.plate(outline, -0.012, 0.0, kPanelGray);
    }
    for (const CockpitItem& item : cockpit_items()) {
        add_static_item(solid, body_from_surface(item.surface), item);
    }
    for (const Dial& dial : dials()) {
        add_dial(solid, dial);
    }
    add_attitude_faces(solid);
    add_other_faces(solid);
}

SwitchPositions untouched(const CockpitDesign& design) {
    return {std::vector<int>(design.items.size()), std::nullopt};
}

core::MeshData cockpit_switches(const CockpitDesign& design, const SwitchPositions& positions) {
    SolidBuilder solid;
    const auto items = design.items;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (is_movable(items[i].kind)) {
            add_switch(solid, design.body_from_surface(items[i].surface), items[i], positions.clicks.at(i),
                       positions.held == i);
        }
    }
    return solid.take();
}

std::optional<std::size_t> hook_switch(const CockpitDesign& design) {
    const auto items = design.items;
    const auto button = std::ranges::find_if(items, [](const CockpitItem& item) {
        return (item.kind == Kind::kLegendKey || item.kind == Kind::kPaddle) && item.text == "HOOK";
    });
    if (button != items.end()) {
        return static_cast<std::size_t>(button - items.begin());
    }
    const auto label = std::ranges::find_if(
        items, [](const CockpitItem& item) { return item.kind == Kind::kText && item.text == "HOOK"; });
    std::optional<std::size_t> best;
    double nearest_mm = 40.0;
    for (std::size_t i = 0; label != items.end() && i < items.size(); ++i) {
        const double away_mm = std::hypot(items[i].x_mm - label->x_mm, items[i].y_mm - label->y_mm);
        if (items[i].kind == Kind::kToggle && items[i].surface == label->surface && away_mm < nearest_mm) {
            nearest_mm = away_mm;
            best = i;
        }
    }
    return best;
}

std::optional<std::size_t> switch_beside(const CockpitDesign& design, std::string_view label) {
    constexpr double kReachMm = 40.0;
    const auto items = design.items;
    std::optional<std::size_t> best;
    double nearest_mm = kReachMm;
    for (const CockpitItem& word : items) {
        if (word.kind != Kind::kText || word.text != label || label.empty()) {
            continue;
        }
        for (std::size_t i = 0; i < items.size(); ++i) {
            const Kind kind = items[i].kind;
            const double away_mm = std::hypot(items[i].x_mm - word.x_mm, items[i].y_mm - word.y_mm);
            if ((kind == Kind::kToggle || kind == Kind::kKnob || kind == Kind::kGuarded ||
                 kind == Kind::kPaddle) &&
                items[i].surface == word.surface && away_mm < nearest_mm) {
                nearest_mm = away_mm;
                best = i;
            }
        }
    }
    return best;
}

WorkingSwitches working_switches(const CockpitDesign& design) {
    return {switch_beside(design, design.labels.engine), switch_beside(design, design.labels.parking_brake),
            switch_beside(design, design.labels.panel_lights), switch_beside(design, design.labels.flaps)};
}

double panel_light(int clicks) {
    constexpr std::array kLevels{1.0, 1.6, 0.0, 0.5};
    return kLevels.at(static_cast<std::size_t>(clicks) % kLevels.size());
}

int toggle_position(const CockpitItem& toggle, int clicks) {
    const auto first = static_cast<int>(std::lround(toggle.height_mm));
    if (clicks == 0) {
        return first;
    }
    const int opposite = first == 1 ? -1 : 1;
    return clicks % 2 == 1 ? opposite : -opposite;
}

} // namespace circuit::game
