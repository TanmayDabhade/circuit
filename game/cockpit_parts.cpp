#include "game/cockpit_design.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_paint.h"
#include "game/cockpit_panels.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <string_view>

namespace circuit::game {
namespace {

// Estimates, as no source gives them: docs/reference/F16C_COCKPIT.md.
constexpr double kMetersPerMillimeter = 0.001;
constexpr glm::dvec3 kStickPivotM{0.2965, 0.545, -3.205};
constexpr double kThrottleTravelM = 0.16;
constexpr double kPedalTravelM = 0.025; ///< Each way.
constexpr double kPedalForwardM = -3.83;
constexpr double kPedalPivotHeightM = 0.33;
constexpr double kGearHandleReachM = 0.085;
const double kGearHandleSwingRad = glm::radians(23.0);

glm::dmat4 at_point(const glm::dvec3& point) {
    return glm::translate(glm::dmat4(1.0), point);
}

glm::dmat4 about(const glm::dvec3& point, double angle_rad, const glm::dvec3& axis) {
    return glm::rotate(at_point(point), angle_rad, axis) * at_point(-point);
}

/// Hinge of the gear handle, behind the middle of its slot. Its x axis is the hinge.
glm::dmat4 gear_hinge() {
    return glm::translate(body_from_surface(Surface::kLeftAux),
                          glm::dvec3(from_drawing(Surface::kLeftAux, 1338, 2107), -0.012));
}

void add_stick(SolidBuilder& solid) {
    // The grip is turned 12 degrees clockwise and leans to the pilot's hand.
    solid.set_frame(glm::rotate(at_point(kStickPivotM), glm::radians(-12.0), glm::dvec3(0.0, 1.0, 0.0)));
    solid.skin({ring({0.0, 0.0, 0.0}, {0.027, 0.0, 0.0}, {0.0, 0.0, 0.027}),
                ring({0.0, 0.010, 0.0}, {0.019, 0.0, 0.0}, {0.0, 0.0, 0.021}),
                ring({0.0, 0.020, 0.0}, {0.016, 0.0, 0.0}, {0.0, 0.0, 0.020})},
               kRubber);
    const auto slice = [](double y, double z, double half_x, double half_z) {
        return ring({0.0, y, z}, {half_x, 0.0, 0.0}, {0.0, 0.0, half_z}, 2.6, 24);
    };
    solid.skin({slice(0.018, 0.002, 0.021, 0.028), slice(0.026, 0.002, 0.022, 0.030),
                slice(0.032, 0.001, 0.016, 0.021), slice(0.055, -0.002, 0.0165, 0.022),
                slice(0.078, -0.004, 0.0155, 0.021), slice(0.096, -0.006, 0.0165, 0.023),
                slice(0.110, -0.008, 0.021, 0.029), slice(0.126, -0.009, 0.0225, 0.031),
                slice(0.136, -0.009, 0.020, 0.028), slice(0.141, -0.009, 0.012, 0.018)},
               kDarkGray);
    // Trigger and paddle.
    solid.rod({{0.0, 0.104, -0.036}, {0.0, 0.095, -0.040}, {0.0, 0.083, -0.036}, {0.0, 0.076, -0.028}},
              0.0035, kMetal);
    solid.box({-0.004, 0.028, -0.031}, {0.004, 0.056, -0.027}, kDarkMetal);
    // Head: trim hat in the middle, weapon release on the left, the other hats on the side of the thumb.
    const auto hat = [&](const glm::dvec3& place, const glm::dvec3& out, const Paint& paint, double radius) {
        solid.rod({place, place + out * 0.007}, 0.003, kBlack);
        solid.rod({place + out * 0.007, place + out * 0.0105}, radius, paint, 14);
    };
    const glm::dvec3 up(0.0, 1.0, 0.0);
    hat({0.003, 0.139, -0.013}, up, kKnobGray, 0.0062);
    hat({-0.013, 0.135, -0.004}, glm::normalize(glm::dvec3(-0.4, 1.0, 0.2)), kRed, 0.0050);
    const glm::dvec3 thumb = glm::normalize(glm::dvec3(-1.0, 0.25, 0.55));
    hat({-0.017, 0.124, 0.006}, thumb, kKnobGray, 0.0058);
    hat({-0.013, 0.106, 0.006}, thumb, kKnobGray, 0.0055);
    hat({-0.004, 0.120, 0.019}, glm::normalize(glm::dvec3(-0.2, 0.2, 1.0)), kKnobGray, 0.0052);
}

void add_throttle(SolidBuilder& solid) {
    const glm::dvec3 foot(-0.505, 0.486, -3.03);
    solid.set_frame(at_point(foot));
    solid.box({-0.009, 0.0, -0.022}, {0.009, 0.004, 0.022}, kMetal);
    solid.skin({ring({0.0, 0.002, 0.0}, {0.006, 0.0, 0.0}, {0.0, 0.0, 0.016}, 4.0),
                ring({0.010, 0.030, 0.0}, {0.007, 0.0, 0.0}, {0.0, 0.0, 0.015}, 4.0),
                ring({0.034, 0.058, 0.0}, {0.010, 0.0, 0.0}, {0.0, 0.0, 0.016}, 4.0)},
               kDarkGray);
    // The grip lies across, sloping down towards the wall, thicker where the palm rests.
    const glm::dvec3 axis = glm::normalize(glm::dvec3(1.0, 0.30, 0.0));
    const glm::dvec3 up(-axis.y, axis.x, 0.0);
    const auto slice = [&](double along, double half_up, double half_z, double z) {
        return ring(glm::dvec3(0.050, 0.074, z) + axis * along, up * half_up, {0.0, 0.0, half_z}, 2.6, 24);
    };
    solid.skin({slice(-0.034, 0.010, 0.014, 0.0), slice(-0.028, 0.017, 0.023, 0.0),
                slice(-0.004, 0.021, 0.030, 0.002), slice(0.022, 0.021, 0.031, 0.003),
                slice(0.044, 0.019, 0.028, 0.0), slice(0.052, 0.012, 0.019, 0.0)},
               kDarkGray);
    // Under the thumb, on the inner end: speed brake, radio, cursor. Range knob on the outer side.
    const glm::dvec3 end = glm::dvec3(0.050, 0.074, 0.0) + axis * 0.051;
    const auto button = [&](double z, double height, double radius, const Paint& paint) {
        const glm::dvec3 base = end + up * height + glm::dvec3(0.0, 0.0, z);
        solid.rod({base, base + axis * 0.007}, radius, paint, 14);
    };
    button(-0.012, 0.004, 0.0060, kKnobGray);
    button(0.003, 0.007, 0.0052, kKnobGray);
    button(0.014, -0.002, 0.0048, kMetal);
    button(-0.002, -0.008, 0.0040, kRed);
    solid.rod({{0.054, 0.086, -0.028}, {0.054, 0.088, -0.037}}, 0.009, kKnobGray, 16);
}

void add_gear_handle(SolidBuilder& solid) {
    // Built level, straight out of the panel; cockpit_part_pose() swings it.
    solid.set_frame(gear_hinge());
    solid.box({-0.0035, -0.004, 0.0}, {0.0035, 0.004, kGearHandleReachM - 0.014}, kMetal);
    // A small wheel, 38 mm across and 16 mm wide.
    solid.set_frame(glm::rotate(solid.frame() * at_point({0.0, 0.0, kGearHandleReachM}), glm::radians(90.0),
                                glm::dvec3(0.0, 1.0, 0.0)));
    solid.turned(std::array<glm::dvec2, 6>{{{0.0125, -0.0065},
                                            {0.0165, -0.008},
                                            {0.019, -0.0045},
                                            {0.019, 0.0045},
                                            {0.0165, 0.008},
                                            {0.0125, 0.0065}}},
                 kRubber, 32);
}

void add_gear_handle_light(SolidBuilder& solid, const Paint& paint) {
    solid.set_frame(glm::rotate(gear_hinge() * at_point({0.0, 0.0, kGearHandleReachM}), glm::radians(90.0),
                                glm::dvec3(0.0, 1.0, 0.0)));
    solid.cylinder({0.0, 0.0}, -0.0066, 0.0066, 0.0125, 0.0125, paint, 24);
}

void add_pedal(SolidBuilder& solid, double side) {
    const glm::dvec3 pivot(side * kPedalApartM, kPedalPivotHeightM, kPedalForwardM);
    solid.set_frame(at_point(pivot));
    // Carriage, two arms, and the plate for the foot with its bars.
    solid.box({-0.022, -0.028, -0.03}, {0.022, 0.0, 0.03}, kKnobGray);
    for (const double x : {-0.05, 0.05}) {
        solid.rod({{x * 0.6, -0.01, 0.0}, {x, 0.05, -0.012}, {x, 0.19, -0.046}}, 0.006, kMetal);
    }
    solid.set_frame(glm::rotate(solid.frame(), glm::radians(-15.0), glm::dvec3(1.0, 0.0, 0.0)));
    solid.box({-0.055, 0.035, -0.004}, {0.055, 0.205, 0.003}, kDarkGray);
    for (int i = 0; i < 6; ++i) {
        const double y = 0.050 + 0.028 * i;
        solid.box({-0.052, y, 0.003}, {0.052, y + 0.008, 0.008}, kKnobGray);
    }
    solid.box({-0.055, 0.020, -0.004}, {0.055, 0.035, 0.022}, kDarkGray); // For the heel.
    for (const double x : {-0.058, 0.055}) {
        solid.box({x, 0.030, -0.004}, {x + 0.003, 0.205, 0.022}, kDarkGray);
    }
}

void add_ball(SolidBuilder& solid, bool standby) {
    const Ball ball = attitude_ball(standby);
    solid.set_frame(ball.body_from_center);
    const double r = ball.radius_m;
    // Towards the pilot at rest, `up_deg` above the horizon and `right_deg` along it.
    const auto point = [&](double up_deg, double right_deg, double radius) {
        const double up = glm::radians(up_deg);
        const double right = glm::radians(right_deg);
        return radius *
               glm::dvec3(std::cos(up) * std::sin(right), std::sin(up), std::cos(up) * std::cos(right));
    };
    const Paint sky = paint_from(0x8FA6B8, 0.12);
    const Paint earth = paint_from(0x2A2320, 0.08);
    for (const bool upper : {true, false}) {
        std::vector<std::vector<glm::dvec3>> rings;
        for (int i = 0; i <= 8; ++i) {
            const double up = (upper ? 1.0 : -1.0) * std::min(90.0 * i / 8, 89.9);
            std::vector<glm::dvec3> one;
            one.reserve(40);
            for (int j = 0; j < 40; ++j) {
                one.push_back(point(up, j * 9.0, r));
            }
            rings.push_back(one);
        }
        if (!upper) {
            std::ranges::reverse(rings);
        }
        solid.skin(rings, upper ? sky : earth, true, false);
    }
    const auto arc = [&](double up_deg, double half_deg, double width, const Paint& paint) {
        const int pieces = std::max(static_cast<int>(half_deg / 5.0), 1);
        for (int i = -pieces; i < pieces; ++i) {
            const glm::dvec3 from = point(up_deg, half_deg * i / pieces, r * 1.004);
            const glm::dvec3 to = point(up_deg, half_deg * (i + 1) / pieces, r * 1.004);
            const glm::dvec3 across =
                glm::normalize(glm::cross(glm::normalize(from), to - from)) * width / 2.0;
            solid.face({from - across, to - across, to + across, from + across}, paint);
        }
    };
    arc(0.0, 180.0, 0.0009, kWhite);
    for (int up = 10; up <= 80; up += 10) {
        const double half = up % 30 == 0 ? 24.0 : 12.0;
        arc(up, half, 0.0006, kBlack);
        arc(-up, half, 0.0006, kWhite);
    }
}

void add_compass_card(SolidBuilder& solid) {
    solid.set_frame(glm::translate(body_from_surface(Surface::kPedestal),
                                   glm::dvec3(from_drawing(Surface::kPedestal, 2115, 2007), kNeedleHeightM)));
    const double radius = 0.0312;
    solid.cylinder({0.0, 0.0}, -0.001, 0.0, radius, radius, kPlateBlack, 48);
    constexpr std::array<std::string_view, 12> kNames = {"N", "3",  "6",  "E", "12", "15",
                                                         "S", "21", "24", "W", "30", "33"};
    for (int i = 0; i < 72; ++i) {
        const double angle = glm::radians(i * 5.0);
        const glm::dvec2 out(std::sin(angle), std::cos(angle));
        solid.line(out * (i % 2 == 0 ? 0.0262 : 0.0282), out * 0.0305, 0.0003, 0.0004, kLettering);
        if (i % 6 == 0) {
            solid.text(out * 0.0222, 0.0003, 0.0046, kNames.at(static_cast<std::size_t>(i / 6)), kLettering,
                       -angle);
        }
    }
    // The aircraft's own needle: a plain pointer to north, so the card reads at a glance.
    solid.line({0.0, -0.012}, {0.0, 0.012}, 0.0003, 0.0009, kLettering);
    solid.line({-0.003, 0.008}, {0.0, 0.0125}, 0.0003, 0.0008, kLettering);
    solid.line({0.003, 0.008}, {0.0, 0.0125}, 0.0003, 0.0008, kLettering);
}

glm::dmat4 magnetic_compass_center() {
    return glm::translate(body_from_surface(Surface::kRightAux),
                          glm::dvec3(from_drawing(Surface::kRightAux, 2932, 1925), 0.002));
}

void add_magnetic_compass(SolidBuilder& solid) {
    // The drum floats and shows its near side, so east is on the left of north.
    solid.set_frame(magnetic_compass_center());
    const double radius = 0.0205;
    constexpr double kHalfM = 0.009;
    std::vector<std::vector<glm::dvec3>> rings;
    for (const double y : {-kHalfM, kHalfM}) {
        rings.push_back(ring({0.0, y, 0.0}, {radius, 0.0, 0.0}, {0.0, 0.0, -radius}, 2.0, 40));
    }
    solid.skin(rings, kDarkGray);
    constexpr std::array<std::string_view, 12> kNames = {"N", "3",  "6",  "E", "12", "15",
                                                         "S", "21", "24", "W", "30", "33"};
    const glm::dmat4 center = solid.frame();
    for (int i = 0; i < 36; ++i) {
        solid.set_frame(glm::rotate(center, glm::radians(-i * 10.0), glm::dvec3(0.0, 1.0, 0.0)) *
                        at_point({0.0, 0.0, radius + 0.0002}));
        solid.line({0.0, -kHalfM + 0.001}, {0.0, -kHalfM + (i % 3 == 0 ? 0.006 : 0.004)}, 0.0, 0.0004,
                   kLettering);
        if (i % 3 == 0) {
            solid.text({0.0, 0.0035}, 0.0, 0.0055, kNames.at(static_cast<std::size_t>(i / 3)), kLettering);
        }
    }
}

void add_needle(SolidBuilder& solid, const Dial& dial, CockpitPart part) {
    const double radius = from_drawing(dial.radius_px);
    solid.set_frame(glm::translate(
        body_from_surface(dial.surface),
        glm::dvec3(from_drawing(dial.surface, dial.center_px.x, dial.center_px.y), kNeedleHeightM)));
    const double length = radius * (part == CockpitPart::kHourHand ? 0.52 : 0.82);
    const double width = radius * (part == CockpitPart::kMinuteHand ? 0.045 : 0.07);
    const double z = part == CockpitPart::kMinuteHand ? 0.0008 : 0.0;
    solid.plate({{-width * 0.6, -radius * 0.12},
                 {width * 0.6, -radius * 0.12},
                 {width, length * 0.8},
                 {0.0, length},
                 {-width, length * 0.8}},
                z, z + 0.0005, kLettering);
    solid.cylinder({0.0, 0.0}, z, z + 0.0012, radius * 0.16, radius * 0.14, kKnobGray, 16);
}

void add_indexer(SolidBuilder& solid, CockpitPart part) {
    // Shapes and colours as on the aircraft: a green ring between two red and amber arrows.
    const bool nose_wheel = part == CockpitPart::kNoseWheelLight;
    solid.set_frame(glm::translate(body_from_surface(Surface::kMain),
                                   glm::dvec3(nose_wheel ? 0.116 : -0.119, 0.030, 0.0355)));
    const double s = 0.007;
    if (part == CockpitPart::kIndexerHigh) {
        const Paint paint = paint_from(0xFF3020, kLampGlow);
        solid.line({-s, 0.027}, {0.0, 0.017}, 0.0, 0.0024, paint);
        solid.line({s, 0.027}, {0.0, 0.017}, 0.0, 0.0024, paint);
    } else if (part == CockpitPart::kIndexerLow) {
        const Paint paint = paint_from(0xFFB020, kLampGlow);
        solid.line({-s, -0.027}, {0.0, -0.017}, 0.0, 0.0024, paint);
        solid.line({s, -0.027}, {0.0, -0.017}, 0.0, 0.0024, paint);
    } else {
        const Paint paint = paint_from(0x40F060, kLampGlow);
        if (nose_wheel) {
            solid.text({0.0, 0.004}, 0.0, 0.006, "NWS", paint);
            solid.text({0.0, -0.006}, 0.0, 0.006, "A/R", paint);
            return;
        }
        for (int i = 0; i < 20; ++i) {
            const double a = glm::radians(i * 18.0);
            const double b = glm::radians((i + 1) * 18.0);
            solid.line(glm::dvec2(std::cos(a), std::sin(a)) * 0.0075,
                       glm::dvec2(std::cos(b), std::sin(b)) * 0.0075, 0.0, 0.0024, paint);
        }
    }
}

const Dial* dial_of(CockpitPart part) {
    for (const Dial& dial : dials()) {
        if (std::ranges::find(dial.needles, part) != dial.needles.end()) {
            return &dial;
        }
    }
    return nullptr;
}

double needle_value(CockpitPart part, const CockpitReadings& r, double local_time_h) {
    switch (part) {
    case CockpitPart::kAirspeedNeedle:
        return r.airspeed_kt;
    case CockpitPart::kAltimeterNeedle:
        return r.altitude_ft - 1000.0 * std::floor(r.altitude_ft / 1000.0);
    case CockpitPart::kOilNeedle:
        return r.oil_pressure_psi;
    case CockpitPart::kNozzleNeedle:
        return r.nozzle_percent;
    case CockpitPart::kRpmNeedle:
        return r.engine_rpm_percent;
    case CockpitPart::kTemperatureNeedle:
        return r.turbine_temperature_c;
    case CockpitPart::kFuelNeedle:
        return r.fuel_lb / 2.0; // Two halves of the fuel system, which the simulation keeps equal.
    case CockpitPart::kHydraulicNeedleA:
    case CockpitPart::kHydraulicNeedleB:
        return r.engine_rpm_percent > 0.0 ? 3000.0 : 0.0; // The regulated pressure of both systems.
    case CockpitPart::kEpuFuelNeedle:
        return 100.0;
    case CockpitPart::kCabinNeedle:
        return r.cabin_altitude_ft;
    case CockpitPart::kHourHand:
        return std::fmod(local_time_h, 12.0);
    case CockpitPart::kMinuteHand:
        return (local_time_h - std::floor(local_time_h)) * 12.0;
    default:
        return 0.0;
    }
}

} // namespace

core::MeshData cockpit_part(CockpitPart part) {
    SolidBuilder solid;
    switch (part) {
    case CockpitPart::kStick:
        add_stick(solid);
        break;
    case CockpitPart::kThrottle:
        add_throttle(solid);
        break;
    case CockpitPart::kGearHandle:
        add_gear_handle(solid);
        add_gear_handle_light(solid, dimmed(kRed, 0.25));
        break;
    case CockpitPart::kGearHandleLight: {
        add_gear_handle_light(solid, paint_from(0xFF2010, kLampGlow));
        // A hair larger than the dark lamp it covers.
        core::MeshData& mesh = solid.mesh();
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            mesh.positions[i] += mesh.normals[i] * 0.0004F;
        }
        break;
    }
    case CockpitPart::kGearLights:
        solid.set_frame(body_from_surface(Surface::kLeftAux));
        for (const glm::dvec2& light :
             {glm::dvec2(1236, 1891), glm::dvec2(1203, 1938), glm::dvec2(1268, 1938)}) {
            solid.cylinder(from_drawing(Surface::kLeftAux, light.x, light.y), 0.003, 0.0045, 0.0048, 0.0036,
                           paint_from(0x30F050, kLampGlow));
        }
        break;
    case CockpitPart::kSpeedBrakeOpen:
        // The window of the indicator in cockpit_layout.cpp, left of the gear handle.
        solid.set_frame(body_from_surface(Surface::kLeftAux));
        for (int i = 0; i < 9; ++i) {
            const int row = i / 3;
            const glm::dvec2 dot_mm(-168.8 + 4.6 * (i % 3 - 1), 129.1 + 6.2 * (row - 1));
            solid.cylinder(dot_mm * 0.001, 0.003, 0.0034, 0.0013, 0.0013, paint_from(0xE8E8E0));
        }
        break;
    case CockpitPart::kHookLight: {
        solid.set_frame(body_from_surface(Surface::kRightAux));
        const glm::dvec2 middle(0.0974, 0.1672); // The lamp of the same name in cockpit_layout.cpp.
        const glm::dvec2 half(0.0105, 0.0030);
        solid.box({middle - half, 0.0026}, {middle + half, 0.0032}, paint_from(0xF0B020, kLampGlow));
        solid.text(middle, 0.0033, 0.0032, "HOOK", kBlack);
        break;
    }
    case CockpitPart::kPedalLeft:
        add_pedal(solid, -1.0);
        break;
    case CockpitPart::kPedalRight:
        add_pedal(solid, 1.0);
        break;
    case CockpitPart::kAttitudeBall:
        add_ball(solid, false);
        break;
    case CockpitPart::kStandbyBall:
        add_ball(solid, true);
        break;
    case CockpitPart::kCompassCard:
        add_compass_card(solid);
        break;
    case CockpitPart::kMagneticCompass:
        add_magnetic_compass(solid);
        break;
    case CockpitPart::kIndexerHigh:
    case CockpitPart::kIndexerOnSpeed:
    case CockpitPart::kIndexerLow:
    case CockpitPart::kNoseWheelLight:
        add_indexer(solid, part);
        break;
    default:
        add_needle(solid, *dial_of(part), part);
        break;
    }
    return solid.take();
}

double needle_angle_deg(CockpitPart needle, double value) {
    const Dial* const dial = dial_of(needle);
    if (dial == nullptr) {
        return 0.0;
    }
    const std::span<const Mark> marks = dial->marks;
    if (value <= marks.front().value) {
        return marks.front().angle_deg;
    }
    for (std::size_t i = 1; i < marks.size(); ++i) {
        if (value <= marks[i].value) {
            const double part = (value - marks[i - 1].value) / (marks[i].value - marks[i - 1].value);
            return marks[i - 1].angle_deg + part * (marks[i].angle_deg - marks[i - 1].angle_deg);
        }
    }
    return marks.back().angle_deg;
}

PartPose cockpit_part_pose(CockpitPart part, const CockpitReadings& r, double local_time_h) {
    const glm::dvec3 x(1.0, 0.0, 0.0);
    const glm::dvec3 y(0.0, 1.0, 0.0);
    const glm::dvec3 z(0.0, 0.0, 1.0);
    const auto turned = [](const glm::dmat4& frame, const glm::dmat4& turn) {
        return frame * turn * glm::inverse(frame);
    };
    const glm::dmat4 still(1.0);
    switch (part) {
    case CockpitPart::kStick: {
        // The real one hardly moves: it measures force. This shows what is commanded.
        constexpr double kLeanRad = glm::radians(9.0);
        return {about(kStickPivotM, r.hands.pitch * kLeanRad, x) *
                about(kStickPivotM, -r.hands.roll * kLeanRad, z)};
    }
    case CockpitPart::kThrottle:
        return {at_point({0.0, 0.0, (0.5 - r.hands.throttle) * kThrottleTravelM})};
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight: {
        const double angle = (2.0 * r.hands.gear_handle - 1.0) * kGearHandleSwingRad;
        const bool moving = r.gear_extension > 0.0 && r.gear_extension < 1.0;
        return {turned(gear_hinge(), glm::rotate(still, angle, x)),
                part == CockpitPart::kGearHandle || moving};
    }
    case CockpitPart::kGearLights:
        return {still, r.gear_extension >= 1.0};
    case CockpitPart::kSpeedBrakeOpen:
        return {still, r.speed_brake > 0.02};
    case CockpitPart::kHookLight:
        return {still, r.hook > 0.0};
    case CockpitPart::kPedalLeft:
    case CockpitPart::kPedalRight: {
        const double side = part == CockpitPart::kPedalLeft ? -1.0 : 1.0;
        const double brake = part == CockpitPart::kPedalLeft ? r.hands.brake_left : r.hands.brake_right;
        const glm::dvec3 pivot(side * kPedalApartM, kPedalPivotHeightM, kPedalForwardM);
        // Right pedal forward for yaw to the right. The toes push the top of the plate for the brakes.
        return {at_point({0.0, 0.0, -side * r.hands.yaw * kPedalTravelM}) *
                about(pivot, -brake * glm::radians(12.0), x)};
    }
    case CockpitPart::kAttitudeBall:
    case CockpitPart::kStandbyBall:
        return {turned(attitude_ball(part == CockpitPart::kStandbyBall).body_from_center,
                       glm::rotate(glm::rotate(still, r.bank_rad, z), r.pitch_rad, x))};
    case CockpitPart::kCompassCard: {
        const glm::dmat4 center =
            glm::translate(body_from_surface(Surface::kPedestal),
                           glm::dvec3(from_drawing(Surface::kPedestal, 2115, 2007), 0.0));
        return {turned(center, glm::rotate(still, r.heading_rad, z))};
    }
    case CockpitPart::kMagneticCompass:
        return {turned(magnetic_compass_center(), glm::rotate(still, r.heading_rad, y))};
    case CockpitPart::kIndexerHigh:
        return {still, r.gear_extension > 0.0 && !r.on_ground && r.angle_of_attack_deg > 13.0};
    case CockpitPart::kIndexerOnSpeed:
        return {still, r.gear_extension > 0.0 && !r.on_ground && r.angle_of_attack_deg >= 11.0 &&
                           r.angle_of_attack_deg <= 15.0};
    case CockpitPart::kIndexerLow:
        return {still, r.gear_extension > 0.0 && !r.on_ground && r.angle_of_attack_deg < 13.0};
    case CockpitPart::kNoseWheelLight:
        return {still, r.on_ground};
    default: {
        const Dial& dial = *dial_of(part);
        const glm::dmat4 center =
            glm::translate(body_from_surface(dial.surface),
                           glm::dvec3(from_drawing(dial.surface, dial.center_px.x, dial.center_px.y), 0.0));
        const double angle = needle_angle_deg(part, needle_value(part, r, local_time_h));
        return {turned(center, glm::rotate(still, -glm::radians(angle), z))};
    }
    }
}

glm::dmat4 f16c_gear_hinge() {
    return gear_hinge();
}

std::optional<CockpitTarget> cockpit_target(const CockpitDesign& design, const glm::dvec3& eye_m,
                                            const glm::dvec3& direction, double gear_handle) {
    std::optional<CockpitTarget> best;
    double nearest = 1e9;
    // The handle first: it stands out from its panel.
    const glm::dmat4 hinge =
        glm::rotate(design.body_from_gear_hinge, (2.0 * gear_handle - 1.0) * kGearHandleSwingRad,
                    glm::dvec3(1.0, 0.0, 0.0));
    const glm::dvec3 handle(hinge * glm::dvec4(0.0, 0.0, kGearHandleReachM, 1.0));
    const double along = glm::dot(handle - eye_m, direction);
    if (along > 0.0 && glm::distance(eye_m + direction * along, handle) < 0.024) {
        return CockpitTarget{true, 0};
    }
    const auto items = design.items;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const CockpitItem& item = items[i];
        if (!is_movable(item.kind)) {
            continue;
        }
        const glm::dmat4 surface = design.body_from_surface(item.surface);
        const glm::dvec3 center(surface * glm::dvec4(item.x_mm * kMetersPerMillimeter,
                                                     item.y_mm * kMetersPerMillimeter, 0.006, 1.0));
        const double towards = glm::dot(direction, glm::dvec3(surface[2]));
        if (towards >= -0.05) {
            continue; // Seen from behind, or along the panel.
        }
        const double distance = glm::dot(center - eye_m, glm::dvec3(surface[2])) / towards;
        if (distance <= 0.0) {
            continue;
        }
        const double miss = glm::distance(eye_m + direction * distance, center);
        const double wide =
            item.kind == Kind::kLegendKey || item.kind == Kind::kThumbwheel || item.kind == Kind::kTouchKey
                ? std::min(item.width_mm, item.height_mm)
                : item.width_mm;
        const double reach = std::max(wide / 2.0, 7.0) * kMetersPerMillimeter;
        if (miss > reach) {
            continue;
        }
        if (distance + miss < nearest) { // Of neighbours, the one whose centre is closer.
            nearest = distance + miss;
            best = CockpitTarget{false, i};
        }
    }
    return best;
}

} // namespace circuit::game
