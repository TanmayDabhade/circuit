#include "game/cockpit_grips.h"

#include "game/cockpit_paint.h"

#include <array>
#include <cmath>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <numbers>
#include <string_view>
#include <vector>

namespace circuit::game {
namespace {

constexpr Paint kGrip{0.042, 0.044, 0.044, 0.0, Finish::kPolymer};
/// Of the F-35: matt all over, and its knobs are as dark as the rest.
constexpr Paint kMattGrip{0.034, 0.035, 0.038, 0.0, Finish::kRubber};
constexpr Paint kDarkKnob{0.016, 0.016, 0.018, 0.0, Finish::kPolymer};
constexpr Paint kKnob{0.33, 0.33, 0.32, 0.0, Finish::kPolymer};
constexpr Paint kCollar{0.020, 0.020, 0.021, 0.0, Finish::kPolymer};
constexpr Paint kButtonRed{0.60, 0.012, 0.010, 0.0, Finish::kPolymer};
constexpr Paint kHole{0.004, 0.004, 0.004, 0.0, Finish::kFlat};
constexpr Paint kPrint{0.62, 0.62, 0.58, 0.0, Finish::kFlat};
constexpr Paint kSteel{0.45, 0.46, 0.47, 0.0, Finish::kMetal};

/// z along `out`, y as far up as that allows, so that lettering stands upright.
glm::dmat4 facing(const glm::dvec3& place, const glm::dvec3& out, const glm::dvec3& up = {0.0, 1.0, 0.0}) {
    const glm::dvec3 z = glm::normalize(out);
    const glm::dvec3 x = glm::normalize(glm::cross(up, z));
    return {glm::dvec4(x, 0.0), glm::dvec4(glm::cross(z, x), 0.0), glm::dvec4(z, 0.0),
            glm::dvec4(place, 1.0)};
}

/// Adds one thing in a frame of its own, and puts the old one back.
template <typename Add> void within(SolidBuilder& solid, const glm::dmat4& frame, const Add& add) {
    const glm::dmat4 before = solid.frame();
    solid.set_frame(before * frame);
    add();
    solid.set_frame(before);
}

/// The swelling of the grip that a switch stands in.
void add_collar(SolidBuilder& solid, double radius) {
    solid.turned(std::array<glm::dvec2, 5>{{{radius * 1.45, -0.0045},
                                            {radius * 1.34, -0.0005},
                                            {radius * 1.18, 0.0012},
                                            {radius * 1.06, 0.0012},
                                            {radius * 1.04, -0.001}}},
                 kCollar, 28);
}

/// A knob with straight ribs along its sides, and a top with grooves.
void add_ribbed_knob(SolidBuilder& solid, double radius, double height, int ribs,
                     const Paint& paint = kKnob) {
    add_collar(solid, radius);
    const auto star = [&](double z, double size) {
        std::vector<glm::dvec3> points;
        points.reserve(static_cast<std::size_t>(ribs) * 4);
        for (int i = 0; i < ribs * 4; ++i) {
            const double angle = 2.0 * std::numbers::pi * i / (ribs * 4);
            const double r = radius * size * (i % 4 < 2 ? 1.0 : 0.90);
            points.emplace_back(r * std::cos(angle), r * std::sin(angle), z);
        }
        return points;
    };
    solid.skin({star(-0.001, 0.96), star(height - 0.0008, 1.0), star(height, 0.92)}, paint);
    for (const double y : {-0.45, 0.0, 0.45}) {
        const double half = radius * std::sqrt(1.0 - y * y) * 0.82;
        solid.box({-half, radius * y - 0.0006, height - 0.0002}, {half, radius * y + 0.0006, height + 0.0006},
                  paint);
    }
}

/// Four ways to push, each with its own horn.
void add_castle_hat(SolidBuilder& solid, double radius) {
    add_collar(solid, radius);
    solid.cylinder({0.0, 0.0}, -0.001, 0.0045, radius * 0.5, radius * 0.5, kCollar, 16);
    solid.turned(
        std::array<glm::dvec2, 4>{
            {{radius * 0.6, 0.0035}, {radius, 0.0050}, {radius, 0.0068}, {radius * 0.55, 0.0062}}},
        kCollar, 24);
    solid.cylinder({0.0, 0.0}, 0.0045, 0.0062, radius * 0.56, radius * 0.56, kCollar, 16);
    for (int i = 0; i < 4; ++i) {
        within(solid, glm::rotate(glm::dmat4(1.0), i * std::numbers::pi / 2.0, glm::dvec3(0.0, 0.0, 1.0)),
               [&] {
                   for (const double along : {0.48, 0.68, 0.88}) {
                       solid.box({-radius * 0.34, radius * along - 0.0005, 0.0060},
                                 {radius * 0.34, radius * along + 0.0005, 0.0070 + 0.0014 * along}, kCollar);
                   }
               });
    }
}

/// A cone with rings: the trim switch on top of the stick.
void add_ringed_hat(SolidBuilder& solid, double radius, const Paint& paint = kKnob) {
    add_collar(solid, radius * 0.9);
    std::vector<glm::dvec2> profile{{radius * 0.7, 0.001}, {radius, 0.0030}};
    constexpr int kRings = 7;
    for (int i = 0; i < kRings; ++i) {
        const double share = 1.0 - static_cast<double>(i) / kRings;
        const double z = 0.0034 + 0.0062 * static_cast<double>(i) / kRings;
        profile.emplace_back(radius * share, z);
        profile.emplace_back(radius * (share - 0.03), z + 0.0009);
        profile.emplace_back(radius * (share - 0.11), z + 0.0006);
    }
    profile.emplace_back(0.0, 0.0100);
    solid.turned(profile, paint, 28);
}

void add_push_button(SolidBuilder& solid, double radius, double height, const Paint& paint) {
    solid.turned(
        std::array<glm::dvec2, 4>{
            {{radius * 1.5, -0.002}, {radius * 1.45, 0.0025}, {radius * 1.12, 0.0025}, {radius * 1.1, 0.0}}},
        kSteel, 24);
    solid.turned(
        std::array<glm::dvec2, 4>{
            {{radius, 0.0}, {radius, height - 0.0007}, {radius * 0.85, height}, {0.0, height + 0.0002}}},
        paint, 24);
}

void add_screw(SolidBuilder& solid, double radius) {
    solid.turned(
        std::array<glm::dvec2, 4>{
            {{radius * 1.25, 0.0004}, {radius * 1.05, 0.0005}, {radius * 0.95, -0.0015}, {0.0, -0.0015}}},
        kHole, 16);
}

SolidBuilder::Section across(double y, double z, double half_x, double half_z, double squareness) {
    return {{0.0, y, z}, {half_x, 0.0, 0.0}, {0.0, 0.0, half_z}, squareness};
}

SolidBuilder::Section along_x(double x, double y, double z, double half_up, double half_z,
                              double squareness) {
    return {{x, y, z}, {0.0, half_up, 0.0}, {0.0, 0.0, half_z}, squareness};
}

void print(SolidBuilder& solid, const glm::dvec3& place, const glm::dvec3& out, const glm::dvec3& up,
           std::string_view text, double capital = 0.0021) {
    within(solid, facing(place, out, up), [&] { solid.text({0.0, 0.0}, 0.0, capital, text, kPrint); });
}

/// What a stick stands on, which measures the force.
void add_stick_foot(SolidBuilder& solid) {
    // A bolted ring, then two turned collars.
    within(solid, facing({0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, -1.0}), [&] {
        solid.turned(
            std::array<glm::dvec2, 5>{
                {{0.0300, -0.004}, {0.0300, 0.0045}, {0.0285, 0.0060}, {0.0225, 0.0060}, {0.0225, 0.0}}},
            kSteel, 40);
        for (int i = 0; i < 8; ++i) {
            const double angle = glm::radians(22.5 + 45.0 * i);
            const glm::dvec2 at(0.0262 * std::cos(angle), 0.0262 * std::sin(angle));
            solid.cylinder(at, 0.005, 0.0082, 0.0021, 0.0019, kDarkMetal, 6);
        }
        solid.turned(std::array<glm::dvec2, 7>{{{0.0225, 0.005},
                                                {0.0225, 0.0155},
                                                {0.0215, 0.0165},
                                                {0.0195, 0.0165},
                                                {0.0195, 0.0190},
                                                {0.0205, 0.0200},
                                                {0.0205, 0.0290}}},
                     kCollar, 36);
        solid.turned(std::array<glm::dvec2, 2>{{{0.0228, 0.0105}, {0.0228, 0.0125}}}, kSteel, 36);
    });
}

} // namespace

void add_stick_grip(SolidBuilder& solid) {
    add_stick_foot(solid);
    // The shelf that the hand rests on, wider to the rear right.
    solid.loft({{{0.0, 0.0250, 0.000}, {0.018, 0.0, 0.0}, {0.0, 0.0, 0.022}, 2.2},
                {{0.002, 0.0275, 0.004}, {0.029, 0.0, 0.0}, {0.0, 0.0, 0.037}, 2.3},
                {{0.003, 0.0310, 0.005}, {0.033, 0.0, 0.0}, {0.0, 0.0, 0.041}, 2.3},
                {{0.003, 0.0345, 0.005}, {0.030, 0.0, 0.0}, {0.0, 0.0, 0.038}, 2.3},
                {{0.001, 0.0360, 0.002}, {0.019, 0.0, 0.0}, {0.0, 0.0, 0.024}, 2.3}},
               kGrip, 4, 40);
    // The shaft, with a waist for the fingers, and the head that hangs over in front. Its rear slopes away
    // from the pilot and carries the switches for the thumb.
    solid.loft({across(0.0330, 0.000, 0.0185, 0.0235, 2.4), across(0.0420, 0.000, 0.0165, 0.0212, 2.5),
                across(0.0620, -0.001, 0.0158, 0.0202, 2.5), across(0.0850, -0.003, 0.0162, 0.0210, 2.5),
                across(0.1060, -0.007, 0.0176, 0.0238, 2.5), across(0.1220, -0.013, 0.0206, 0.0298, 2.6),
                across(0.1380, -0.018, 0.0236, 0.0338, 2.7), across(0.1540, -0.022, 0.0246, 0.0338, 2.8),
                across(0.1690, -0.028, 0.0238, 0.0290, 2.8), across(0.1800, -0.034, 0.0200, 0.0215, 2.6),
                across(0.1855, -0.037, 0.0120, 0.0130, 2.3), across(0.1865, -0.038, 0.0020, 0.0020, 2.0)},
               kGrip, 5, 40);
    // Boss of the countermeasures switch, where the thumb falls.
    solid.loft({{{-0.010, 0.1000, 0.002}, {0.0, 0.0130, 0.0}, {0.0, 0.0, 0.0135}, 2.0},
                {{-0.0165, 0.1005, 0.003}, {0.0, 0.0125, 0.0}, {0.0, 0.0, 0.0130}, 2.0},
                {{-0.0215, 0.1010, 0.004}, {0.0, 0.0095, 0.0}, {0.0, 0.0, 0.0100}, 2.0}},
               kGrip, 4, 28);
    within(solid, facing({-0.0215, 0.1010, 0.0045}, {-0.92, 0.10, 0.36}),
           [&] { add_ribbed_knob(solid, 0.0072, 0.0065, 9); });

    const glm::dvec3 slope(0.0, 0.66, 0.75);
    within(solid, facing({0.0065, 0.1745, -0.0075}, slope), [&] { add_ringed_hat(solid, 0.0098); });
    within(solid, facing({-0.0135, 0.1715, -0.0065}, {-0.30, 0.66, 0.72}),
           [&] { add_push_button(solid, 0.0048, 0.0075, kButtonRed); });
    within(solid, facing({-0.0115, 0.1490, 0.0105}, {-0.34, 0.22, 0.91}),
           [&] { add_castle_hat(solid, 0.0070); });
    within(solid, facing({0.0118, 0.1480, 0.0105}, {0.34, 0.22, 0.91}),
           [&] { add_castle_hat(solid, 0.0076); });
    within(solid, facing({0.0235, 0.1600, -0.0330}, {1.0, 0.12, -0.10}),
           [&] { add_push_button(solid, 0.0042, 0.0058, kKnob); });
    within(solid, facing({-0.0150, 0.0500, 0.0085}, {-0.90, 0.0, 0.42}),
           [&] { add_push_button(solid, 0.0032, 0.0040, kKnob); });
    print(solid, {0.0065, 0.1625, 0.0022}, slope, {0.0, 1.0, 0.0}, "TRIM", 0.0018);

    // Trigger in its slot, and the paddle in front of the little finger.
    solid.box({-0.0062, 0.0935, -0.0330}, {0.0062, 0.1230, -0.0285}, kHole);
    solid.loft({{{0.0, 0.1190, -0.0345}, {0.0048, 0.0, 0.0}, {0.0, 0.0022, 0.0040}, 3.0},
                {{0.0, 0.1110, -0.0405}, {0.0050, 0.0, 0.0}, {0.0, 0.0008, 0.0032}, 3.0},
                {{0.0, 0.1020, -0.0395}, {0.0050, 0.0, 0.0}, {0.0, -0.0006, 0.0030}, 3.0},
                {{0.0, 0.0940, -0.0355}, {0.0046, 0.0, 0.0}, {0.0, -0.0012, 0.0026}, 3.0}},
               kButtonRed, 5, 20);
    solid.loft({{{0.0, 0.0330, -0.0300}, {0.0070, 0.0, 0.0}, {0.0, 0.0, 0.0022}, 4.0},
                {{0.0, 0.0480, -0.0330}, {0.0075, 0.0, 0.0}, {0.0, 0.0, 0.0016}, 4.0},
                {{0.0, 0.0680, -0.0375}, {0.0080, 0.0, 0.0}, {0.0, 0.0, 0.0014}, 4.0}},
               kDarkMetal, 4, 20);
    solid.rod({{-0.0095, 0.0345, -0.0295}, {0.0095, 0.0345, -0.0295}}, 0.0024, kSteel, 12);
    // Where its two halves are screwed together.
    for (const auto& [y, z] : {std::pair{0.0700, 0.002}, std::pair{0.1300, -0.030}}) {
        for (const double side : {-1.0, 1.0}) {
            within(solid, facing({side * (y > 0.1 ? 0.0226 : 0.0158), y, z}, {side, 0.0, 0.0}),
                   [&] { add_screw(solid, 0.0021); });
        }
    }
}

/// From the foot of the arm to the outer end of the grip.
constexpr double kGripInwardM = 0.020;

void add_single_throttle(SolidBuilder& solid) {
    // Foot and arm, which leans in over the console: the grip must pass the canopy rail. Its front edge has
    // teeth, for the friction.
    solid.box({-0.007, -0.002, -0.026}, {0.007, 0.004, 0.026}, kSteel);
    solid.loft({{{0.000, 0.002, 0.000}, {0.0045, 0.0, 0.0}, {0.0, 0.0, 0.0210}, 5.0},
                {{0.007, 0.018, 0.000}, {0.0050, 0.0, 0.0}, {0.0, 0.0, 0.0190}, 5.0},
                {{0.019, 0.038, 0.001}, {0.0058, 0.0, 0.0}, {0.0, 0.0, 0.0175}, 5.0},
                {{0.027, 0.056, 0.002}, {0.0065, 0.0, 0.0}, {0.0, 0.0, 0.0190}, 5.0},
                {{kGripInwardM + 0.008, 0.072, 0.002}, {0.0070, 0.0, 0.0}, {0.0, 0.0, 0.0200}, 5.0}},
               kKnobGray, 5, 32);
    for (int i = 0; i < 9; ++i) {
        const double y = 0.008 + 0.0042 * i;
        const double x = y < 0.018 ? 0.39 * y : 0.007 + 0.6 * (y - 0.018);
        solid.box({x - 0.004, y, 0.0165}, {x + 0.004, y + 0.0022, 0.0215}, kSteel);
    }
    solid.set_frame(solid.frame() * glm::translate(glm::dmat4(1.0), glm::dvec3(kGripInwardM, 0.0, 0.0)));
    // The grip: a horn at the outer end that stops the palm, a saddle for it, and a broad head.
    solid.loft({along_x(-0.0060, 0.0740, 0.000, 0.0020, 0.0020, 2.0),
                along_x(-0.0050, 0.0740, 0.000, 0.0170, 0.0150, 2.2),
                along_x(0.0010, 0.0760, 0.000, 0.0290, 0.0235, 2.3),
                along_x(0.0140, 0.0790, 0.000, 0.0325, 0.0265, 2.3),
                along_x(0.0300, 0.0740, 0.001, 0.0265, 0.0250, 2.3),
                along_x(0.0500, 0.0650, 0.002, 0.0200, 0.0225, 2.3),
                along_x(0.0760, 0.0630, 0.002, 0.0185, 0.0230, 2.3),
                along_x(0.1000, 0.0645, 0.002, 0.0195, 0.0275, 2.4),
                along_x(0.1220, 0.0650, 0.002, 0.0212, 0.0345, 2.5),
                along_x(0.1400, 0.0625, 0.002, 0.0200, 0.0345, 2.6),
                along_x(0.1520, 0.0590, 0.002, 0.0155, 0.0270, 2.5),
                along_x(0.1575, 0.0570, 0.002, 0.0080, 0.0150, 2.2),
                along_x(0.1585, 0.0565, 0.002, 0.0020, 0.0020, 2.0)},
               kGrip, 5, 40);
    const glm::dvec3 rear(0.0, 0.0, 1.0);
    within(solid, facing({0.1385, 0.0770, 0.0170}, {0.42, 0.74, 0.52}, -rear),
           [&] { add_ribbed_knob(solid, 0.0080, 0.0115, 10); });
    within(solid, facing({0.1380, 0.0620, 0.0355}, {0.40, 0.16, 0.90}),
           [&] { add_ribbed_knob(solid, 0.0076, 0.0105, 10); });
    within(solid, facing({0.1140, 0.0560, 0.0325}, {0.02, -0.22, 0.97}), [&] {
        add_collar(solid, 0.0066);
        solid.turned(
            std::array<glm::dvec2, 5>{
                {{0.0066, 0.0}, {0.0066, 0.0062}, {0.0060, 0.0070}, {0.0045, 0.0062}, {0.0, 0.0055}}},
            kKnob, 24);
    });
    within(solid, facing({0.1530, 0.0560, 0.0040}, {1.0, 0.10, 0.0}),
           [&] { add_ribbed_knob(solid, 0.0115, 0.0100, 16); });
    within(solid, facing({0.1390, 0.0745, -0.0245}, {0.50, 0.50, -0.71}, rear), [&] {
        solid.cylinder({0.0, 0.0}, -0.004, 0.0045, 0.0050, 0.0050, kSteel, 20);
        solid.set_frame(solid.frame() * glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 0.0, 0.004)));
        add_ribbed_knob(solid, 0.0085, 0.0135, 12);
    });
    within(solid, facing({0.1130, 0.0830, -0.0120}, {0.05, 0.90, -0.42}, rear),
           [&] { add_castle_hat(solid, 0.0070); });
    const glm::dvec3 top(0.10, 0.96, 0.26);
    print(solid, {0.1180, 0.0858, 0.0075}, top, -rear, "DOG FIGHT");
    print(solid, {0.1130, 0.0768, 0.0262}, {0.05, 0.62, 0.78}, -rear, "SPD BRK");
    print(solid, {0.0900, 0.0650, 0.0270}, {0.0, 0.02, 1.0}, {0.0, 1.0, 0.0}, "RDR CURSOR");
    print(solid, {0.0930, 0.0836, 0.0000}, {0.0, 1.0, 0.0}, -rear, "VHF IFF UHF");
    // The release of the cut-off: a finger bar in front of the palm, and the plate that it turns on.
    solid.loft({along_x(-0.008, 0.0980, -0.022, 0.0045, 0.0080, 5.0),
                along_x(0.012, 0.1010, -0.027, 0.0042, 0.0075, 5.0),
                along_x(0.026, 0.0990, -0.034, 0.0030, 0.0060, 4.0),
                along_x(0.048, 0.0940, -0.040, 0.0022, 0.0045, 3.0),
                along_x(0.062, 0.0900, -0.042, 0.0016, 0.0030, 2.5)},
               kDarkMetal, 5, 24);
    solid.rod({{-0.004, 0.1010, -0.0240}, {0.010, 0.1040, -0.0270}}, 0.0035, kSteel, 14);
    for (const glm::dvec3& place : {glm::dvec3(0.0260, 0.0860, 0.0195), glm::dvec3(0.1020, 0.0790, 0.0160)}) {
        within(solid, facing(place, {0.0, 0.62, 0.78}), [&] { add_screw(solid, 0.0026); });
    }
}

void add_twin_throttles(SolidBuilder& solid, double apart_m) {
    const double half = apart_m / 2.0;
    const double side_m = half - 0.0012; // A hair's breadth between the two.
    for (const double side : {-1.0, 1.0}) {
        within(solid, glm::translate(glm::dmat4(1.0), glm::dvec3(side * half, 0.0, 0.0)), [&] {
            solid.loft({across(-0.004, 0.0, 0.0055, 0.0170, 5.0), across(0.022, 0.002, 0.0055, 0.0140, 5.0),
                        across(0.044, 0.002, 0.0075, 0.0150, 5.0)},
                       kSteel, 4, 28);
            solid.loft({across(0.0340, 0.002, 0.0080, 0.0150, 3.0),
                        across(0.0400, 0.002, side_m * 0.72, 0.0240, 3.0),
                        across(0.0540, 0.001, side_m * 0.96, 0.0350, 3.2),
                        across(0.0740, -0.002, side_m, 0.0405, 3.4),
                        across(0.0930, -0.007, side_m, 0.0410, 3.4),
                        across(0.1080, -0.012, side_m * 0.95, 0.0350, 3.2),
                        across(0.1170, -0.016, side_m * 0.74, 0.0230, 2.8),
                        across(0.1195, -0.018, side_m * 0.2, 0.0060, 2.2)},
                       kGrip, 5, 44);
            // Ridges for the palm.
            for (int i = 0; i < 5; ++i) {
                const double z = 0.0060 + 0.0052 * i;
                const double y = 0.1146 - 0.0009 * i * i;
                solid.rod({{-side_m * 0.58, y, z}, {side_m * 0.58, y, z}}, 0.0011, kGrip, 8);
            }
            within(solid, facing({0.0, 0.0780, 0.0384}, {0.0, 0.1, 1.0}), [&] { add_screw(solid, 0.0024); });
        });
    }
    // Under the thumb, on the inner side of the right one: brake, cursor and radio.
    const double inner = 2.0 * half - 0.0012;
    within(solid, facing({inner, 0.0980, -0.0220}, {1.0, 0.18, 0.0}), [&] { add_castle_hat(solid, 0.0072); });
    within(solid, facing({inner, 0.0960, 0.0010}, {1.0, 0.18, 0.0}),
           [&] { add_ribbed_knob(solid, 0.0070, 0.0090, 10); });
    within(solid, facing({inner, 0.0760, -0.0120}, {1.0, 0.0, 0.0}), [&] {
        add_collar(solid, 0.0075);
        solid.turned(
            std::array<glm::dvec2, 5>{
                {{0.0075, 0.0}, {0.0075, 0.0055}, {0.0068, 0.0064}, {0.0050, 0.0055}, {0.0, 0.0048}}},
            kKnob, 24);
    });
    within(solid, facing({inner, 0.0740, 0.0120}, {1.0, 0.0, 0.0}),
           [&] { add_push_button(solid, 0.0044, 0.0055, kButtonRed); });
    print(solid, {inner + 0.0004, 0.0855, 0.0010}, {1.0, 0.05, 0.0}, {0.0, 1.0, 0.0}, "SPD BRK", 0.0019);
    print(solid, {inner + 0.0004, 0.0870, -0.0240}, {1.0, 0.05, 0.0}, {0.0, 1.0, 0.0}, "COMM", 0.0019);
    // Under the fingers in front: a knob on each, and a wheel on the outer side of the left one.
    for (const double x : {-half, half}) {
        within(solid, facing({x, 0.0880, -0.0465}, {0.0, 0.05, -1.0}),
               [&] { add_ribbed_knob(solid, 0.0068, 0.0080, 9); });
    }
    within(solid, facing({-inner, 0.0900, -0.0080}, {-1.0, 0.15, 0.0}),
           [&] { add_ribbed_knob(solid, 0.0090, 0.0060, 14); });
    // The lifts that let them go behind idle.
    for (const double x : {-half, half}) {
        solid.loft({{{x, 0.0560, -0.0340}, {0.0090, 0.0, 0.0}, {0.0, 0.0030, 0.0}, 4.0},
                    {{x, 0.0580, -0.0460}, {0.0100, 0.0, 0.0}, {0.0, 0.0022, 0.0}, 4.0},
                    {{x, 0.0550, -0.0540}, {0.0085, 0.0, 0.0}, {0.0, 0.0016, 0.0}, 4.0}},
                   kDarkMetal, 4, 20);
    }
}

void add_slab_throttles(SolidBuilder& solid, double apart_m) {
    const double half = apart_m / 2.0;
    const double side_m = half - 0.0010;
    for (const double side : {-1.0, 1.0}) {
        within(solid, glm::translate(glm::dmat4(1.0), glm::dvec3(side * half, 0.0, 0.0)), [&] {
            solid.loft({across(-0.004, 0.0, 0.0055, 0.0200, 5.0), across(0.024, 0.0, 0.0055, 0.0200, 5.0)},
                       kSteel, 2, 24);
            // Seen from the side: flat below, round over the knuckles, and steep in front.
            solid.loft({across(0.0170, 0.001, side_m * 0.86, 0.0400, 9.0),
                        across(0.0200, 0.001, side_m, 0.0450, 9.0),
                        across(0.0450, -0.001, side_m, 0.0470, 8.0),
                        across(0.0640, -0.003, side_m, 0.0440, 7.0),
                        across(0.0780, -0.006, side_m * 0.98, 0.0370, 6.0),
                        across(0.0860, -0.009, side_m * 0.90, 0.0270, 5.0),
                        across(0.0885, -0.010, side_m * 0.70, 0.0150, 4.0)},
                       kMattGrip, 4, 44);
            // A groove that the finger finds, along the top.
            solid.loft({{{0.0, 0.0868, 0.0160}, {side_m * 0.34, 0.0, 0.0}, {0.0, 0.0016, 0.0}, 4.0},
                        {{0.0, 0.0898, 0.0000}, {side_m * 0.34, 0.0, 0.0}, {0.0, 0.0016, 0.0}, 4.0},
                        {{0.0, 0.0880, -0.0260}, {side_m * 0.34, 0.0, 0.0}, {0.0, 0.0016, 0.0}, 4.0}},
                       kDarkKnob, 4, 16);
            within(solid, facing({0.0, 0.0480, 0.0462}, {0.0, 0.05, 1.0}), [&] { add_screw(solid, 0.0024); });
        });
    }
    // Under the thumb at the inner side of the right one.
    const double inner = 2.0 * half - 0.0010;
    within(solid, facing({inner, 0.0620, -0.0260}, {1.0, 0.10, 0.0}), [&] { add_castle_hat(solid, 0.0072); });
    within(solid, facing({inner, 0.0620, -0.0040}, {1.0, 0.10, 0.0}),
           [&] { add_ringed_hat(solid, 0.0088, kDarkKnob); });
    within(solid, facing({inner, 0.0600, 0.0180}, {1.0, 0.10, 0.0}),
           [&] { add_ribbed_knob(solid, 0.0066, 0.0080, 10, kDarkKnob); });
    within(solid, facing({inner, 0.0400, -0.0140}, {1.0, 0.0, 0.0}),
           [&] { add_push_button(solid, 0.0044, 0.0050, kCollar); });
    within(solid, facing({inner, 0.0400, 0.0080}, {1.0, 0.0, 0.0}),
           [&] { add_push_button(solid, 0.0044, 0.0050, kCollar); });
    // A wheel at the rear of the right one, and a knob in front of each for the fingers.
    within(solid, facing({half, 0.0700, 0.0395}, {0.0, 0.45, 0.89}),
           [&] { add_ribbed_knob(solid, 0.0110, 0.0085, 16, kDarkKnob); });
    for (const double x : {-half, half}) {
        within(solid, facing({x, 0.0560, -0.0470}, {0.0, 0.10, -1.0}),
               [&] { add_ribbed_knob(solid, 0.0068, 0.0070, 9, kDarkKnob); });
    }
}

void add_barrel_throttles(SolidBuilder& solid, double apart_m) {
    constexpr Paint kCast{0.17, 0.175, 0.18, 0.0, Finish::kMetal};
    constexpr double kUpM = 0.066;
    constexpr double kRadiusM = 0.0335;
    const double half = apart_m / 2.0;
    const double side_m = half - 0.0012;
    // Round across, a little longer than high; `x` is along the barrel.
    const auto round = [&](double x, double size) {
        return SolidBuilder::Section{
            {x, kUpM, 0.0}, {0.0, kRadiusM * size, 0.0}, {0.0, 0.0, kRadiusM * 1.10 * size}, 2.3};
    };
    for (const double side : {-1.0, 1.0}) {
        const double middle = side * half;
        within(solid, glm::translate(glm::dmat4(1.0), glm::dvec3(middle, 0.0, 0.0)), [&] {
            solid.loft({across(-0.004, 0.0, 0.0060, 0.0200, 5.0), across(0.020, 0.0, 0.0060, 0.0180, 5.0),
                        across(0.040, 0.0, 0.0110, 0.0190, 4.0)},
                       kCast, 3, 24);
            solid.loft({round(-side_m, 0.80), round(-side_m + 0.0020, 0.93), round(-side_m + 0.0065, 0.99),
                        round(0.0, 1.0), round(side_m - 0.0065, 0.99), round(side_m - 0.0020, 0.93),
                        round(side_m, 0.80)},
                       kCast, 3, 44);
            // The band that holds the two halves of the casting together.
            solid.loft({round(-side_m * 0.50, 0.99), round(-side_m * 0.48, 1.022),
                        round(-side_m * 0.30, 1.022), round(-side_m * 0.28, 0.99)},
                       kSteel, 1, 44);
            for (const double turn : {0.5, 1.7}) {
                const glm::dvec3 out(0.0, std::sin(turn), std::cos(turn));
                within(solid, facing(glm::dvec3(side_m * 0.45, kUpM, 0.0) + out * (kRadiusM * 1.03), out),
                       [&] { add_screw(solid, 0.0024); });
            }
        });
    }
    // At the inner end, under the thumb: three ribbed buttons and a switch.
    const double inner = 2.0 * half - 0.0012;
    const auto oval = [&](const glm::dvec3& at, double wide, double high) {
        within(solid, facing(at, {1.0, 0.0, 0.0}), [&] {
            solid.skin({ring({0.0, 0.0, -0.001}, {wide * 1.18, 0.0, 0.0}, {0.0, high * 1.18, 0.0}, 2.4, 28),
                        ring({0.0, 0.0, 0.0012}, {wide * 1.14, 0.0, 0.0}, {0.0, high * 1.14, 0.0}, 2.4, 28)},
                       kCollar);
            solid.skin({ring({0.0, 0.0, 0.0}, {wide, 0.0, 0.0}, {0.0, high, 0.0}, 2.4, 28),
                        ring({0.0, 0.0, 0.0046}, {wide, 0.0, 0.0}, {0.0, high, 0.0}, 2.4, 28),
                        ring({0.0, 0.0, 0.0056}, {wide * 0.86, 0.0, 0.0}, {0.0, high * 0.86, 0.0}, 2.4, 28)},
                       kSteel);
            for (const double y : {-0.5, -0.17, 0.17, 0.5}) {
                solid.box({-wide * 0.62, high * y - 0.0006, 0.0054}, {wide * 0.62, high * y + 0.0006, 0.0063},
                          kSteel);
            }
        });
    };
    oval({inner - 0.0006, kUpM + 0.0110, 0.0100}, 0.0080, 0.0072);
    oval({inner - 0.0006, kUpM - 0.0130, 0.0060}, 0.0078, 0.0062);
    oval({inner - 0.0006, kUpM + 0.0060, -0.0140}, 0.0062, 0.0100);
    // In front a hat for the fingers of each, on top the switch for the radios, and a wheel at the rear.
    for (const double x : {-half, half}) {
        within(solid, facing({x, kUpM - 0.004, -kRadiusM * 1.08}, {0.0, -0.1, -1.0}),
               [&] { add_ribbed_knob(solid, 0.0075, 0.0080, 9); });
    }
    within(solid, facing({inner - 0.0120, kUpM + 0.0270, -0.0210}, {0.0, 0.78, -0.62}),
           [&] { add_castle_hat(solid, 0.0070); });
    within(solid, facing({half, kUpM + 0.0080, kRadiusM * 1.07}, {0.0, 0.25, 1.0}),
           [&] { add_ribbed_knob(solid, 0.0085, 0.0055, 14, kDarkKnob); });
}

void add_sliding_throttle(SolidBuilder& solid) {
    // The stem in the slot, and the hull: widest low down, with a ridge along its outer side, falling away to
    // the rear and drawn up in front.
    solid.loft({across(-0.004, 0.0, 0.0050, 0.0260, 5.0), across(0.022, 0.0, 0.0060, 0.0280, 5.0)}, kSteel, 3,
               24);
    const auto hull = [](double y, double x, double z, double half_x, double half_z, double rise,
                         double squareness) {
        return SolidBuilder::Section{
            {x, y, z}, {half_x, 0.0, 0.0}, {0.0, -rise * half_z, half_z}, squareness};
    };
    solid.loft({hull(0.0150, 0.000, 0.002, 0.0300, 0.0420, 0.00, 3.4),
                hull(0.0180, 0.000, 0.002, 0.0430, 0.0560, 0.00, 3.4),
                hull(0.0250, 0.000, 0.001, 0.0480, 0.0620, 0.02, 3.2),
                hull(0.0390, -0.001, 0.000, 0.0470, 0.0615, 0.08, 3.0),
                hull(0.0530, -0.003, -0.002, 0.0430, 0.0560, 0.16, 2.8),
                hull(0.0660, -0.006, -0.006, 0.0350, 0.0470, 0.24, 2.7),
                hull(0.0750, -0.008, -0.010, 0.0240, 0.0340, 0.28, 2.5),
                hull(0.0790, -0.009, -0.012, 0.0110, 0.0170, 0.28, 2.3),
                hull(0.0798, -0.009, -0.013, 0.0015, 0.0025, 0.28, 2.0)},
               kMattGrip, 5, 48);
    // The horn for the thumb: a flat-faced block that leans in and up over the front of the hull.
    const glm::dvec3 face = glm::normalize(glm::dvec3(0.62, 0.34, 0.70));
    const glm::dvec3 up_face =
        glm::normalize(glm::dvec3(0.10, 0.90, -0.52) - face * glm::dot(glm::dvec3(0.10, 0.90, -0.52), face));
    const glm::dvec3 over = glm::cross(up_face, face);
    const glm::dvec3 middle(0.0330, 0.0760, -0.0330);
    const auto block = [&](double out, double half_w, double half_h, double squareness) {
        return SolidBuilder::Section{middle + face * out, over * half_w, up_face * half_h, squareness};
    };
    solid.loft({block(-0.0300, 0.0120, 0.0160, 2.4), block(-0.0240, 0.0200, 0.0260, 2.6),
                block(-0.0100, 0.0235, 0.0320, 3.0), block(0.0060, 0.0240, 0.0330, 3.2),
                block(0.0130, 0.0225, 0.0315, 3.2), block(0.0158, 0.0190, 0.0280, 3.0),
                block(0.0162, 0.0040, 0.0060, 2.2)},
               kMattGrip, 5, 40);
    const auto on_face = [&](double x, double y) { return middle + face * 0.0160 + over * x + up_face * y; };
    within(solid, facing(on_face(0.0015, -0.0070), face), [&] { add_ringed_hat(solid, 0.0125, kDarkKnob); });
    within(solid, facing(on_face(-0.0010, 0.0160), face), [&] { add_castle_hat(solid, 0.0084); });
    within(solid, facing(middle + up_face * 0.0325 + face * 0.0020, up_face, {0.0, 0.0, -1.0}),
           [&] { add_push_button(solid, 0.0046, 0.0050, kCollar); });
    // Under the fingers at the inner side and in front.
    within(solid, facing({0.0465, 0.0330, 0.0170}, {0.97, 0.16, 0.18}),
           [&] { add_ribbed_knob(solid, 0.0074, 0.0085, 10, kDarkKnob); });
    within(solid, facing({0.0425, 0.0350, 0.0420}, {0.84, 0.16, 0.52}),
           [&] { add_ribbed_knob(solid, 0.0068, 0.0095, 8, kDarkKnob); });
    within(solid, facing({-0.0260, 0.0560, -0.0560}, {-0.20, 0.62, -0.75}, {0.0, 0.0, 1.0}),
           [&] { add_ribbed_knob(solid, 0.0066, 0.0075, 10, kDarkKnob); });
    within(solid, facing({-0.0060, 0.0540, -0.0600}, {0.05, 0.50, -0.86}, {0.0, 0.0, 1.0}),
           [&] { add_castle_hat(solid, 0.0066); });
    // The seam between its halves.
    std::vector<glm::dvec3> seam;
    for (int i = 0; i <= 40; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / 40.0;
        seam.emplace_back(
            0.0485 * std::copysign(std::pow(std::abs(std::cos(angle)), 0.63), std::cos(angle)), 0.0250,
            0.001 + 0.0625 * std::copysign(std::pow(std::abs(std::sin(angle)), 0.63), std::sin(angle)));
    }
    solid.rod(seam, 0.0008, kCollar, 6);
}

void add_square_stick_grip(SolidBuilder& solid) {
    add_stick_foot(solid);
    solid.loft({across(0.0270, 0.004, 0.0230, 0.0270, 3.0), across(0.0340, 0.005, 0.0270, 0.0330, 3.0),
                across(0.0400, 0.004, 0.0240, 0.0300, 3.0), across(0.0470, 0.001, 0.0175, 0.0225, 3.0),
                across(0.0700, -0.002, 0.0165, 0.0210, 3.2), across(0.0920, -0.006, 0.0175, 0.0225, 3.4),
                across(0.1080, -0.010, 0.0210, 0.0270, 3.8), across(0.1200, -0.012, 0.0290, 0.0320, 4.4),
                across(0.1400, -0.016, 0.0320, 0.0330, 4.8), across(0.1700, -0.024, 0.0325, 0.0290, 4.8),
                across(0.1850, -0.029, 0.0300, 0.0230, 4.4), across(0.1910, -0.032, 0.0220, 0.0150, 3.6),
                across(0.1925, -0.033, 0.0030, 0.0030, 2.0)},
               kMattGrip, 5, 44);
    // The head's rear face leans away from the pilot.
    const glm::dvec3 face(0.0, 0.33, 0.94);
    within(solid, facing({-0.0190, 0.1690, 0.0045}, face),
           [&] { add_push_button(solid, 0.0052, 0.0060, kButtonRed); });
    within(solid, facing({0.0130, 0.1670, 0.0055}, face), [&] { add_ringed_hat(solid, 0.0110, kDarkKnob); });
    within(solid, facing({-0.0060, 0.1480, 0.0130}, face), [&] { add_castle_hat(solid, 0.0070); });
    within(solid, facing({0.0140, 0.1380, 0.0165}, face), [&] { add_castle_hat(solid, 0.0070); });
    within(solid, facing({-0.0312, 0.1350, 0.0040}, {-1.0, 0.0, 0.15}),
           [&] { add_ribbed_knob(solid, 0.0066, 0.0065, 9, kDarkKnob); });
    // Trigger, and the paddle in front of the little finger.
    solid.box({-0.0070, 0.0920, -0.0370}, {0.0070, 0.1240, -0.0300}, kHole);
    solid.loft({{{0.0, 0.1210, -0.0430}, {0.0052, 0.0, 0.0}, {0.0, 0.0022, 0.0040}, 3.0},
                {{0.0, 0.1120, -0.0485}, {0.0054, 0.0, 0.0}, {0.0, 0.0008, 0.0032}, 3.0},
                {{0.0, 0.1020, -0.0455}, {0.0052, 0.0, 0.0}, {0.0, -0.0006, 0.0030}, 3.0},
                {{0.0, 0.0940, -0.0385}, {0.0048, 0.0, 0.0}, {0.0, -0.0012, 0.0026}, 3.0}},
               kDarkMetal, 5, 20);
    solid.loft({{{0.0170, 0.0400, -0.0250}, {0.0080, 0.0, 0.0}, {0.0, 0.0, 0.0035}, 4.0},
                {{0.0200, 0.0480, -0.0330}, {0.0085, 0.0, 0.0}, {0.0, 0.0, 0.0026}, 4.0},
                {{0.0200, 0.0640, -0.0385}, {0.0080, 0.0, 0.0}, {0.0, 0.0, 0.0022}, 4.0}},
               kDarkMetal, 4, 20);
    for (const double side : {-1.0, 1.0}) {
        within(solid, facing({side * 0.0322, 0.1580, -0.0200}, {side, 0.0, 0.0}),
               [&] { add_screw(solid, 0.0024); });
    }
}

} // namespace circuit::game
