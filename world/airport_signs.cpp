#include "world/airport_signs.h"

#include "engine/core/stroke_font.h"
#include "world/paint_mesh.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <numbers>

namespace circuit::world {
namespace {

using Node = TaxiNode::Kind;
using Panel = SignPanel::Kind;
using Arrow = SignPanel::Arrow;

// Boards. EASA CS ADR-DSN, table N-1, for runways of code number 3 and 4: letters of 400 mm on a face of at
// least 800 mm, 11 to 21 m from the edge of a taxiway and 8 to 15 m from that of a runway, to the near side.
constexpr double kLetterM = 0.4;
constexpr double kFaceM = 0.8;
constexpr double kGapBelowM = 0.3;
constexpr double kThicknessM = 0.25;
constexpr double kMarginM = 0.2; ///< Left and right of the text of a board.
constexpr double kArrowM = 0.5;
constexpr double kFromTaxiwayM = 12.0;
constexpr double kFromRunwayM = 11.0;
constexpr double kBeforeTurnM = 40.0; ///< From a sign to the middle of the turn it announces.

// Lines on the ground.
constexpr double kLineM = 0.3; ///< FAA: taxi lines 6 to 12 inches, holding positions 12 inches.
constexpr double kDashM = 0.9;
constexpr double kPaintLayerM = 0.02; ///< As the runway's markings lie above its asphalt.
constexpr double kStandNumberM = 3.0;

constexpr Paint kYellow{0.75, 0.42, 0.02};
constexpr Paint kFrame{0.06, 0.06, 0.06};

struct BoardColors {
    Paint face;
    Paint text;
};

BoardColors colors(Panel kind) {
    // Lit from inside. Linear colours.
    switch (kind) {
    case Panel::kMandatory:
        return {{0.55, 0.01, 0.01, 0.5}, {0.9, 0.9, 0.9, 1.0}};
    case Panel::kLocation:
        return {{0.01, 0.01, 0.01, 0.0}, {0.9, 0.55, 0.02, 1.0}};
    case Panel::kDirection:
        return {{0.85, 0.5, 0.02, 0.8}, {0.01, 0.01, 0.01, 0.0}};
    }
    return {};
}

double panel_width_m(const SignPanel& panel) {
    return core::text_width(panel.text) * kLetterM + 2.0 * kMarginM +
           (panel.arrow == Arrow::kNone ? 0.0 : kArrowM + kMarginM);
}

/// The reader's forward direction in field coordinates, and the one to their right.
FieldPositionM forward_of(double heading_rad) {
    return {std::sin(heading_rad), std::cos(heading_rad)};
}
FieldPositionM right_of(double heading_rad) {
    return {std::cos(heading_rad), -std::sin(heading_rad)};
}

/// A point of the ground in the axes of the mesh.
glm::dvec3 ground(const FieldPositionM& place, double height_m = kPaintLayerM) {
    return {place.x, height_m, -place.y};
}

} // namespace

double AirportSign::width_m() const {
    double width = 0.0;
    for (const SignPanel& panel : panels) {
        width += panel_width_m(panel);
    }
    return width;
}

std::vector<AirportSign> airport_signs(const Airfield& airfield, const AirportLayout& layout) {
    const Pavement& runway = layout.pavements.front();
    const Pavement& parallel = layout.pavements.at(1);
    const double side = parallel.to_m.x > 0.0 ? 1.0 : -1.0;
    const double to_runway_rad = -side * std::numbers::pi / 2.0;
    const double half_taxiway = (parallel.to_m.x - parallel.from_m.x) / 2.0;
    const double taxiway_x = (parallel.from_m.x + parallel.to_m.x) / 2.0;

    std::vector<FieldPositionM> holds;
    for (const TaxiNode& node : layout.nodes) {
        if (node.kind == Node::kHold) {
            holds.push_back(node.position_m);
        }
    }
    std::ranges::sort(holds, {}, [](const FieldPositionM& hold) { return hold.y; });

    std::vector<AirportSign> signs;
    // `beside_m`: from the reader's line to the near side of the sign, positive to the right.
    const auto add = [&signs](const FieldPositionM& on_line, double heading_rad, double beside_m,
                              std::vector<SignPanel> panels) {
        AirportSign sign{on_line, heading_rad, std::move(panels)};
        const double middle = beside_m + std::copysign(sign.width_m() / 2.0, beside_m);
        sign.position_m += right_of(heading_rad) * middle;
        signs.push_back(std::move(sign));
    };

    const std::string first = runway_designator(airfield); // Landing along the heading.
    const std::string last = runway_designator(airfield, true);
    // Looking at the runway from the right side, its beginning is on the left.
    const std::string both = side > 0.0 ? first + "-" + last : last + "-" + first;
    for (std::size_t i = 0; i < holds.size(); ++i) {
        const FieldPositionM hold = holds[i];
        const std::string name(1, static_cast<char>('B' + i));
        // Where a take-off begins there is only one runway to take.
        const std::string& runway_name = i == 0 ? first : i + 1 == holds.size() ? last : both;
        const SignPanel stop{Panel::kMandatory, runway_name};
        const SignPanel here{Panel::kLocation, name};
        add(hold, to_runway_rad, -half_taxiway - kFromTaxiwayM, {here, stop});
        add(hold, to_runway_rad, half_taxiway + kFromTaxiwayM, {stop, here});

        for (const double direction : {1.0, -1.0}) {
            const double heading = direction > 0.0 ? 0.0 : std::numbers::pi;
            const double along = hold.y - direction * kBeforeTurnM;
            // The runway is on the left of someone going along it with the apron on the right.
            if (along > runway.from_m.y && along < runway.to_m.y) {
                const bool exit_right = side * direction > 0.0;
                add({0.0, along}, heading, (exit_right ? 1.0 : -1.0) * (runway.to_m.x + kFromRunwayM),
                    {{Panel::kDirection, name, exit_right ? Arrow::kRight : Arrow::kLeft}});
            }
            if (along > parallel.from_m.y && along < parallel.to_m.y) {
                const bool turn_right = side * direction < 0.0;
                const SignPanel way{Panel::kDirection, name, turn_right ? Arrow::kRight : Arrow::kLeft};
                const SignPanel on_a{Panel::kLocation, "A"};
                // On the side of the runway, where no aircraft park.
                add({taxiway_x, along}, heading, (turn_right ? 1.0 : -1.0) * (half_taxiway + kFromTaxiwayM),
                    turn_right ? std::vector{on_a, way} : std::vector{way, on_a});
            }
        }
    }
    return signs;
}

core::MeshData taxi_markings(const AirportLayout& layout) {
    core::MeshData mesh;
    const glm::dvec3 up(0.0, 1.0, 0.0);
    const double half_runway = layout.pavements.front().to_m.x;
    const auto line = [&](const FieldPositionM& from, const FieldPositionM& to) {
        // In pieces, because the ground follows the Earth. add_line makes each longer by half its width.
        const FieldPositionM whole = to - from;
        const FieldPositionM cap = glm::normalize(whole) * (kLineM / 2.0);
        const int pieces = std::max(1, static_cast<int>(std::ceil(glm::length(whole) / 100.0)));
        for (int i = 0; i < pieces; ++i) {
            add_line(mesh, ground(from + whole * (static_cast<double>(i) / pieces) + cap),
                     ground(from + whole * ((i + 1.0) / pieces) - cap), up, kLineM, kYellow);
        }
    };
    const auto node = [&](int index) -> const TaxiNode& {
        return layout.nodes.at(static_cast<std::size_t>(index));
    };
    for (const TaxiEdge& edge : layout.edges) {
        FieldPositionM from = node(edge.from).position_m;
        const FieldPositionM to = node(edge.to).position_m;
        if (node(edge.to).kind == Node::kRunway) {
            continue; // Along the runway, which has its own centreline.
        }
        if (node(edge.from).kind == Node::kRunway) {
            from.x = std::copysign(half_runway, to.x);
        }
        line(from, to);
    }

    const double half_taxiway = (layout.pavements.at(1).to_m.x - layout.pavements.at(1).from_m.x) / 2.0;
    for (const TaxiNode& hold : layout.nodes) {
        if (hold.kind != Node::kHold) {
            continue;
        }
        // From the runway outwards: two dashed lines, then two solid ones, with gaps as wide as the lines.
        const double out = hold.position_m.x > 0.0 ? 1.0 : -1.0;
        for (int i = 0; i < 4; ++i) {
            const double x = hold.position_m.x + out * kLineM * (2 * i + 0.5);
            const double from = hold.position_m.y - half_taxiway;
            const double to = hold.position_m.y + half_taxiway;
            const double cap = kLineM / 2.0;
            if (i >= 2) {
                add_line(mesh, ground({x, from + cap}), ground({x, to - cap}), up, kLineM, kYellow);
                continue;
            }
            const int dashes = static_cast<int>(std::ceil((to - from) / (2.0 * kDashM)));
            for (int dash = 0; dash < dashes; ++dash) {
                const double y = from + 2.0 * kDashM * dash;
                const double end = std::min(y + kDashM, to);
                if (end - y > kLineM) {
                    add_line(mesh, ground({x, y + cap}), ground({x, end - cap}), up, kLineM, kYellow);
                }
            }
        }
    }

    for (std::size_t i = 0; i < layout.stands.size(); ++i) {
        // Beside the line and readable for an aircraft that turns in.
        const FieldPositionM stand = node(layout.stands[i]).position_m;
        const double in_rad = layout.stand_heading_rad + std::numbers::pi;
        const FieldPositionM forward = forward_of(in_rad);
        const FieldPositionM right = right_of(in_rad);
        const FieldPositionM corner = stand - forward * 25.0 + right * 1.0;
        add_text(mesh, ground(corner), ground(right, 0.0), ground(forward, 0.0), std::to_string(i + 1),
                 kStandNumberM, kYellow);

        line(stand - right * 3.0, stand + right * 3.0);
    }
    return mesh;
}

void add_arresting_cables(core::MeshData& mesh, const Airfield& airfield) {
    // Discs of 10 ft every 30 ft over the whole width, the middle two beside the centreline:
    // docs/reference/SPEED_BRAKE_AND_HOOK.md.
    constexpr double kDiscM = 10 * 0.3048;
    constexpr double kApartM = 30 * 0.3048;
    constexpr int kSides = 16;
    constexpr double kCableM = 0.03; // 1.25 inches.
    constexpr double kDrumM = 1.2;   // The brake beside the runway; estimated.
    constexpr Paint kSteel{0.03, 0.03, 0.03};
    constexpr Paint kHousing{0.20, 0.21, 0.19};
    const double half_width = airfield.runway_width_m() / 2.0;
    for (const double along : arresting_cables(airfield)) {
        const int discs = 2 * static_cast<int>(std::lround((half_width - kDiscM / 2.0) / kApartM));
        for (int disc = 0; disc < discs; ++disc) {
            const FieldPositionM middle((disc - (discs - 1) / 2.0) * kApartM, along);
            const auto rim = [&](int i) {
                const double angle = 2.0 * std::numbers::pi * i / kSides;
                return ground(middle + FieldPositionM(std::cos(angle), std::sin(angle)) * (kDiscM / 2.0));
            };
            for (int i = 0; i < kSides; i += 2) {
                add_face(mesh, {ground(middle), rim(i), rim(i + 1), rim(i + 2)}, kYellow);
            }
        }
        // As high above the runway as its rubber discs hold it.
        add_box(mesh, ground({-half_width - 8.0, along}, 0.05), {2.0 * half_width + 16.0, 0.0, 0.0},
                {0.0, kCableM, 0.0}, {0.0, 0.0, -kCableM}, kSteel);
        for (const double side : {-1.0, 1.0}) {
            const double x = side * (half_width + 9.0) - kDrumM / 2.0;
            add_box(mesh, ground({x, along - kDrumM / 2.0}, 0.0), {kDrumM, 0.0, 0.0},
                    {0.0, 0.7 * kDrumM, 0.0}, {0.0, 0.0, -kDrumM}, kHousing);
        }
    }
}

void add_signs(core::MeshData& mesh, const std::vector<AirportSign>& signs) {
    const glm::dvec3 up(0.0, 1.0, 0.0);
    for (const AirportSign& sign : signs) {
        const glm::dvec3 right = ground(right_of(sign.heading_rad), 0.0);
        const glm::dvec3 away = ground(forward_of(sign.heading_rad), 0.0);
        const double width = sign.width_m();
        glm::dvec3 corner = ground(sign.position_m, 0.0) - right * (width / 2.0);
        // Two legs and a case, with the boards on its front.
        for (const double leg : {0.2, 0.8}) {
            add_box(mesh, corner + right * (leg * width - 0.05) + away * 0.08, right * 0.1, up * kGapBelowM,
                    away * 0.1, kFrame);
        }
        corner += up * kGapBelowM;
        add_box(mesh, corner - right * 0.05 - up * 0.05, right * (width + 0.1), up * (kFaceM + 0.1),
                away * kThicknessM, kFrame);
        for (const SignPanel& panel : sign.panels) {
            const auto [face, text] = colors(panel.kind);
            const double panel_width = panel_width_m(panel);
            const glm::dvec3 lower = corner - away * 0.01;
            add_face(mesh,
                     {lower, lower + right * panel_width, lower + right * panel_width + up * kFaceM,
                      lower + up * kFaceM},
                     face);
            const glm::dvec3 letters = corner - away * 0.02 + up * ((kFaceM - kLetterM) / 2.0);
            double x = kMarginM;
            const auto arrow = [&](double from, double tip) {
                const glm::dvec3 middle = letters + up * (kLetterM / 2.0);
                const double back = std::copysign(0.18, from - tip);
                const double stroke = core::kFontStrokeWidth * kLetterM;
                add_line(mesh, middle + right * from, middle + right * tip, -away, stroke, text);
                for (const double wing : {-0.14, 0.14}) {
                    add_line(mesh, middle + right * (tip + back) + up * wing, middle + right * tip, -away,
                             stroke, text);
                }
            };
            if (panel.arrow == Arrow::kLeft) {
                arrow(x + kArrowM, x);
                x += kArrowM + kMarginM;
            }
            add_text(mesh, letters + right * x, right, up, panel.text, kLetterM, text);
            if (panel.arrow == Arrow::kRight) {
                x += core::text_width(panel.text) * kLetterM + kMarginM;
                arrow(x, x + kArrowM);
            }
            corner += right * panel_width;
        }
    }
}

} // namespace circuit::world
