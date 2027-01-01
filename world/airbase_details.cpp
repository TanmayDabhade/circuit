#include "world/airport_buildings.h"
#include "world/airport_signs.h"
#include "world/paint_mesh.h"
#include <cmath>
#include <glm/geometric.hpp>
#include <numbers>

namespace circuit::world {
namespace {
using Point = glm::dvec3;
constexpr Point kUp{0, 1, 0};
constexpr Paint kSteel{.16, .2, .22};
constexpr Paint kWhite{.79, .79, .74};
constexpr Paint kYellow{.97, .55, .025};
constexpr Paint kRed{.68, .045, .02};
constexpr Paint kRubber{.024, .026, .03};
constexpr Paint kGlass{.035, .11, .15};
constexpr Paint kLamp{1, .88, .58, .85};

// Centred in plan, with the bottom resting at the given height.
void block(core::MeshData& mesh, Point p, Point size, Paint color) {
    add_box(mesh, p - Point(size.x / 2, 0, -size.z / 2), {size.x, 0, 0}, {0, size.y, 0}, {0, 0, -size.z},
            color);
}

void fence(core::MeshData& mesh, Point start, Point end) {
    const int count = static_cast<int>(std::ceil(glm::length(end - start) / 12.));
    const Point step = (end - start) / static_cast<double>(count);
    const Point normal = glm::normalize(glm::cross(step, kUp));
    for (int i = 0; i < count; ++i) {
        const Point p = start + step * static_cast<double>(i);
        block(mesh, p, {.17, 2.55, .17}, kSteel);
        // Tension wires and diagonal bracing, visible from both sides.
        for (const auto& face : {normal, -normal}) {
            for (double h : {.28, 1.24, 2.2})
                add_line(mesh, p + h * kUp, p + step + h * kUp, face, .075, kSteel);
            add_line(mesh, p + .28 * kUp, p + step + 2.2 * kUp, face, .06, kSteel);
            add_line(mesh, p + 2.2 * kUp, p + step + .28 * kUp, face, .06, kSteel);
        }
    }
    block(mesh, end, {.17, 2.55, .17}, kSteel);
}

// Eight-sided wheel or tank. The last pair of axes spans the circular section.
void cylinder(core::MeshData& mesh, Point centre, Point axis, Point radial, Paint color) {
    const auto other = glm::cross(glm::normalize(axis), radial);
    const auto rim = [&](int i) {
        const double a = i * std::numbers::pi / 4;
        return std::cos(a) * radial + std::sin(a) * other;
    };
    for (int i = 0; i < 8; ++i) {
        const auto a = rim(i), b = rim(i + 1);
        add_face(mesh, {centre + a - axis, centre + b - axis, centre + b + axis, centre + a + axis}, color);
    }
    for (double sign : {-1., 1.}) {
        const auto hub = centre + axis * sign;
        for (int i = 0; i < 8; i += 2)
            add_face(
                mesh,
                {hub, hub + rim(i), hub + rim(i + (sign > 0 ? 1 : -1)), hub + rim(i + (sign > 0 ? 2 : -2))},
                color);
    }
}

enum class Vehicle { kFuel, kTug, kRescue };
void vehicle(core::MeshData& mesh, Point p, Vehicle type) {
    const bool tug = type == Vehicle::kTug;
    const bool fuel = type == Vehicle::kFuel;
    const auto paint = tug ? kYellow : fuel ? kWhite : kRed;
    const double length = tug ? 3.8 : 8.8;
    const double cab = length / 2 - 1.05;
    const double roof = tug ? 1.92 : 2.85;
    const auto part = [&](Point offset, Point size, Paint color) { block(mesh, p + offset, size, color); };
    part({0, .42, 0}, {2.2, .55, length}, paint);
    part({0, .97, cab}, {2.22, roof - 1.85, 1.95}, paint);
    part({0, roof - .88, cab}, {2.15, .88, 1.9}, kGlass);
    part({0, roof, cab}, {2.32, .12, 2.06}, paint);
    part({0, roof + .12, cab}, {.7, .13, .22}, {1, .35, .01, .72});
    for (double sign : {-1., 1.}) {
        part({.84 * sign, .82, length / 2}, {.36, .18, .08}, kLamp);
        for (double axle : {-length * .31, length * .31}) {
            cylinder(mesh, p + Point(sign * 1.09, .48, axle), {.2, 0, 0}, {0, .48, 0}, kRubber);
            cylinder(mesh, p + Point(sign * 1.3, .48, axle), {.025, 0, 0}, {0, .23, 0}, kSteel);
        }
    }
    if (fuel) {
        cylinder(mesh, p + Point(0, 2.05, -1.1), {0, 0, 3.15}, {1.08, 0, 0}, kWhite);
        for (double sign : {-1., 1.})
            part({sign * 1.075, 1.96, -1.1}, {.03, .23, 6.25}, kRed);
    } else if (!tug) {
        part({0, .97, -1.1}, {2.24, 1.84, 6.45}, paint);
        for (int i = 0; i < 3; ++i)
            part({0, 1.2, -3.25 + i * 2.1}, {2.28, 1.28, 1.86}, kSteel);
        part({0, 2.81, -.8}, {1.4, .23, 5.8}, kWhite);
    } else
        part({0, .97, -1.}, {2.2, .36, 1.75}, paint);
}

void service_bay(core::MeshData& mesh, double side, double along) {
    const auto at = [&](double x, double y) { return Point(side * x, .025, -along - y); };
    const auto stripe = [&](double x, double y, double far, double to, Paint color) {
        add_line(mesh, at(x, y), at(far, to), kUp, .24, color);
    };
    // Open lead-in from A, stop bar, wing clearance box and striped equipment lane.
    stripe(180, 0, 267, 0, kYellow);
    stripe(267, -5, 267, 5, kYellow);
    for (double sign : {-1., 1.}) {
        stripe(242, sign * 19, 297, sign * 19, kWhite);
        stripe(297, sign * 19, 297, 0, kWhite);
        for (double x : {245., 291.}) {
            const auto p = at(x, sign * 21);
            block(mesh, p, {.58, .08, .58}, kRubber);
            block(mesh, p + .08 * kUp, {.28, .57, .28}, kYellow);
            block(mesh, p + .65 * kUp, {.2, .16, .2}, kWhite);
        }
    }
    for (int y = -24; y < 24; y += 3)
        stripe(300, y, 304, y + 3, kRed);
    add_text(mesh, at(284, 4 * side), {0, 0, side}, {side, 0, 0}, "MX", 4, kWhite);
    vehicle(mesh, at(312, -12), along < 0 ? Vehicle::kFuel : Vehicle::kRescue);
    vehicle(mesh, at(311, 8), Vehicle::kTug);
    const auto mast = at(324, along < 0 ? -29 : 29);
    block(mesh, mast, {.34, 9.6, .34}, kSteel);
    block(mesh, mast + 9.6 * kUp, {.6, .84, 3.4}, kSteel);
    block(mesh, mast + Point(-side * .33, 9.68, 0), {.09, .65, 3.18}, kLamp);
}

void cross_field(core::MeshData& mesh, const Airfield& field, double offset) {
    const double side = field.apron_side;
    const double half = field.length_m / 2;
    for (double sign : {-1., 1.}) {
        const double z = sign * (half - 30);
        const double edge = field.runway_width_m() / 2;
        for (int i = 0; i < 4; ++i) {
            const double step = (offset + 2 * side * edge) / 4;
            const double x = -side * edge + step * i;
            add_line(mesh, {x, .022, z}, {x + step, .022, z}, kUp, .3, kYellow);
        }
        for (double centre : {0., offset}) {
            const double out = centre == 0 ? -side : side;
            const auto number = runway_designator(field, sign < 0, centre != 0);
            const auto suffix = number.substr(2);
            add_text(mesh, {centre - 2 * sign, .022, sign * (half - 59)}, {sign, 0, 0}, {0, 0, -sign}, suffix,
                     7, kWhite);
            const double hold = centre + 90 * out;
            for (double delta : {0., .65})
                add_line(mesh, {hold + delta * out, .023, z - 11.3}, {hold + delta * out, .023, z + 11.3},
                         kUp, .3, kYellow);

            add_signs(
                mesh,
                {{{hold, -z + 24}, -out * std::numbers::pi / 2, {{SignPanel::Kind::kMandatory, number}}}});
        }
    }
}
} // namespace

void add_airbase_details(core::MeshData& mesh, const Airfield& field, const AirportLayout& layout) {
    const double side = field.apron_side;
    const double half = field.length_m / 2 + 185;
    const double parallel = parallel_runway_m(field);
    const double back = side * 475;
    const double far = parallel == 0 ? -side * 230 : parallel - side * 110;
    // Gates leave the approach light corridors and the service road clear.
    fence(mesh, {back, 0, -half}, {back, 0, -7});
    fence(mesh, {back, 0, 7}, {back, 0, half});
    fence(mesh, {far, 0, -half}, {far, 0, half});
    for (double sign : {-1., 1.}) {
        const double z = sign * half;
        fence(mesh, {back, 0, z}, {side * 40, 0, z});
        fence(mesh, {-side * 40, 0, z}, {parallel == 0 ? far : parallel + side * 40, 0, z});
        if (parallel != 0)
            fence(mesh, {parallel - side * 40, 0, z}, {far, 0, z});
        service_bay(mesh, side, sign * (layout.pavements.at(2).to_m.y - 36));
    }
    if (parallel != 0)
        cross_field(mesh, field, parallel);
    // Service lane along the rear of the occupied stands, with parked equipment clear of the leads.
    const double end = layout.pavements.at(2).to_m.y;
    // Concrete forecourts join the buildings to the service lane, outside the aircraft manoeuvring area.
    for (const auto& building : airport_buildings(field)) {
        const double a = -building.to_m.y, b = -building.from_m.y;
        const double x = side * 342.5;
        block(mesh, {x, -.08, a + (b - a) / 2}, {25, .081, b - a}, {.28, .275, .26});
        for (int seam = 6; a + seam < b; seam += 6)
            add_line(mesh, {side * 330, .012, a + seam}, {side * 355, .012, a + seam}, kUp, .07, kSteel);
        if (building.kind == Building::Kind::kTower) {
            const double z = (a + b) / 2;
            block(mesh, {361 * side, 28, z}, {.18, 5, .18}, kSteel);
            block(mesh, {361 * side, 33, z}, {.45, .45, .45}, {1, .04, .02, 1});
        }
    }
    for (const int index : layout.stands) {
        const double z = -layout.nodes.at(static_cast<std::size_t>(index)).position_m.y;
        for (double sign : {-1., 1.}) {
            add_line(mesh, {257 * side, .024, z + sign * 17}, {297 * side, .024, z + sign * 17}, kUp, .17,
                     kWhite);
            add_line(mesh, {297 * side, .024, z + sign * 17}, {297 * side, .024, z + sign * 12}, kUp, .17,
                     kWhite);
        }
    }
    for (int dash = 4; dash < 2 * end - 6; dash += 10)
        add_line(mesh, {320 * side, .022, dash - end}, {320 * side, .022, dash - end + 5}, kUp, .22, kWhite);
    for (int i = 0; i < field.stands; i += 4) {
        const double z =
            -layout.nodes.at(static_cast<std::size_t>(layout.stands.at(static_cast<std::size_t>(i))))
                 .position_m.y;
        vehicle(mesh, {side * 310, 0, z}, i % 8 == 0 ? Vehicle::kTug : Vehicle::kFuel);
    }
}
} // namespace circuit::world
