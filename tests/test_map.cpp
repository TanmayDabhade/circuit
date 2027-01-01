#include "engine/core/stroke_font.h"
#include "game/chart.h"
#include "game/map_tablet.h"
#include "halden.h"
#include "world/airport_layout.h"
#include "world/terrain_function.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using game::MapTablet;
using input::Key;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction function =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return function;
}

const world::Airfield& airfield(std::string_view ident) {
    return *std::ranges::find(terrain().airfields(), ident, &world::Airfield::ident);
}

glm::ivec3 pixel(const core::Image& image, glm::dvec2 at) {
    const std::size_t i = 4 * (static_cast<std::size_t>(at.y) * image.width + static_cast<std::size_t>(at.x));
    return {image.rgba.at(i), image.rgba.at(i + 1), image.rgba.at(i + 2)};
}

constexpr glm::uvec2 kWindow{1280, 800};

/// A tablet with a mouse and a keyboard.
struct Desk {
    MapTablet tablet{terrain(), halden()};
    input::InputState input;

    bool frame() {
        const bool busy = tablet.update(input, kWindow);
        input.begin_frame();
        return busy;
    }
    bool click(glm::vec2 at) {
        input.set_pointer(at);
        input.set_orbit_button(true);
        const bool busy = frame();
        input.set_orbit_button(false);
        frame();
        return busy;
    }
    void shift_m() {
        input.set_key(Key::kShift, true);
        input.set_key(Key::kM, true);
        frame();
        input.set_key(Key::kM, false);
        input.set_key(Key::kShift, false);
        frame();
    }
};

} // namespace

TEST_CASE("Bearings are true and ranges in nautical miles", "[map]") {
    const world::MapPositionKm here(500.0, 400.0);
    CHECK_THAT(game::bearing_range(here, {500.0, 400.0 - 18.52}).bearing_deg, WithinAbs(360.0, 1e-9));
    CHECK_THAT(game::bearing_range(here, {500.0, 400.0 - 18.52}).range_nm, WithinAbs(10.0, 1e-9));
    CHECK_THAT(game::bearing_range(here, {510.0, 400.0}).bearing_deg, WithinAbs(90.0, 1e-9));
    CHECK_THAT(game::bearing_range(here, {490.0, 410.0}).bearing_deg, WithinAbs(225.0, 1e-9));
}

TEST_CASE("Positions are written in degrees and minutes", "[map]") {
    // The map is centred on 0 N, 150 W.
    CHECK(game::position_text(world::kMapSizeKm / 2.0) == "N00 00.00 W150 00.00");
    const auto place = world::map_from_geodetic({glm::radians(1.51), glm::radians(-149.25), 0.0});
    CHECK(game::position_text(place) == "N01 30.60 W149 15.00");
    CHECK(game::position_text(world::map_from_geodetic(
              {glm::radians(-0.999999), glm::radians(-151.0), 0.0})) == "S01 00.00 W151 00.00");
}

TEST_CASE("Zeros get a stroke and keep their width", "[map]") {
    const std::string text = game::slashed("RWY 09 X 100");
    CHECK(std::ranges::count(text, '0') == 0);
    CHECK(std::ranges::count(text, core::kSlashedZero) == 3);
    CHECK(core::text_width(text) == core::text_width("RWY 09 X 100"));
    CHECK(core::text_strokes(game::slashed("0")).size() == core::text_strokes("0").size() + 1);
}

TEST_CASE("Fields belong to a side", "[map]") {
    CHECK(game::side_of(airfield("BHAL")) == game::Side::kBlue);
    CHECK(game::side_of(airfield("RVOL")) == game::Side::kRed);
    CHECK(game::side_of(airfield("NMER")) == game::Side::kNeutral);
}

TEST_CASE("A chart shows land and sea where they are, coarse at once and fine soon", "[map]") {
    game::ReliefPicture relief(terrain());
    const game::ChartView view{halden().centre_km, 0.1, {300, 400}};
    CHECK(glm::distance(view.map_from_px(view.px_from_map({431.0, 402.0})), glm::dvec2(431.0, 402.0)) < 1e-9);
    const auto wrong = [&] {
        int count = 0;
        for (int y = 5; y < 400; y += 10) {
            for (int x = 5; x < 300; x += 10) {
                const auto place = view.map_from_px({x, y});
                const auto color = relief.color_at(place);
                count += terrain().at(place).water == (color.b > color.r) ? 0 : 1;
            }
        }
        return count;
    };
    const int coarse = wrong();
    CHECK(coarse < 1200 / 5);
    relief.request(view);
    CHECK_FALSE(relief.ready());
    int calls = 0;
    while (!relief.work(std::chrono::microseconds(500)) && calls < 100'000) {
        ++calls;
    }
    CHECK(relief.ready());
    CHECK(calls > 1); // Not all in one frame.
    const int fine = wrong();
    CHECK(fine <= 12); // One in a hundred, on the beach.
    CHECK(fine < coarse);
}

TEST_CASE("The diagram shows the whole airfield with its runway in the right direction", "[map]") {
    for (const world::Airfield& field : terrain().airfields()) {
        CAPTURE(field.ident);
        const auto view = game::diagram_view(field, {420, 520});
        for (const auto& node : world::airport_layout(field).nodes) {
            const auto px = view.px_from_map(world::map_from_field(field, node.position_m));
            CHECK(px.x > 0.0);
            CHECK(px.y > 0.0);
            CHECK(px.x < 420.0);
            CHECK(px.y < 520.0);
        }
        const core::Image image = game::airfield_diagram(field, view, 11.0F);
        // Dark runway between the holding positions, light paper left and right of it.
        const auto on_runway =
            pixel(image, view.px_from_map(world::map_from_field(field, {8.0, 0.2 * field.length_m})));
        CHECK(on_runway.x < 90);
        const auto beside = pixel(image, view.px_from_map(world::map_from_field(
                                             field, {-field.apron_side * 90.0, 0.2 * field.length_m})));
        CHECK(beside.x > 170);
    }
}

TEST_CASE("The tablet turns its pages and gives the mouse back", "[map]") {
    Desk desk;
    CHECK_FALSE(desk.click({100.0F, 500.0F})); // Closed.
    desk.tablet.toggle();
    desk.tablet.show({}, {});
    const auto part = desk.tablet.chart(kWindow);
    REQUIRE(part);
    // It fits below the readout and leaves the middle of the picture free.
    CHECK(part->left_top_px.x >= 0);
    CHECK(part->left_top_px.y > 100);
    CHECK(part->left_top_px.y + static_cast<int>(part->image.height) <= 800);
    CHECK(part->left_top_px.x + static_cast<int>(part->image.width) <= 640);

    CHECK(desk.click(glm::vec2(part->left_top_px) + 3.0F));
    CHECK_FALSE(desk.click({900.0F, 400.0F}));
    CHECK(desk.tablet.page() == MapTablet::Page::kArea);
    desk.shift_m();
    CHECK(desk.tablet.page() == MapTablet::Page::kDiagram);
    desk.shift_m();
    CHECK(desk.tablet.page() == MapTablet::Page::kData);
    desk.shift_m();
    CHECK(desk.tablet.page() == MapTablet::Page::kArea);
    // The cross in the corner.
    const float right = static_cast<float>(part->left_top_px.x) + static_cast<float>(part->image.width);
    desk.click({right - 25.0F, static_cast<float>(part->left_top_px.y) + 20.0F});
    CHECK_FALSE(desk.tablet.is_open());
}

TEST_CASE("Clicking an airfield chooses it, dragging moves the chart", "[map]") {
    Desk desk;
    desk.tablet.toggle();
    game::Ownship own;
    own.position_km = halden().centre_km;
    desk.tablet.show(own, {});
    const auto before = desk.tablet.symbols(kWindow);
    REQUIRE(before.size() == 1);
    const glm::vec2 own_px =
        glm::vec2(before[0].left_top_px) + static_cast<float>(before[0].image.width) / 2.0F;
    // Sterling lies 16 km east and 28 km south of Halden, and the chart is 120 km wide: find it by its place.
    const auto part = desk.tablet.chart(kWindow);
    const double km_per_px = 120.0 / (static_cast<double>(part->image.width) * 32.6 / 34.0);
    const glm::vec2 sterling =
        own_px + glm::vec2((airfield("BSTR").centre_km - halden().centre_km) / km_per_px);
    desk.click(sterling);
    CHECK(desk.tablet.airfield().ident == "BSTR");

    desk.input.set_pointer(own_px);
    desk.input.set_orbit_button(true);
    CHECK(desk.frame());
    for (int i = 1; i <= 5; ++i) {
        desk.input.set_pointer(own_px + glm::vec2(8.0F * static_cast<float>(i), 0.0F));
        desk.input.add_mouse_motion({8.0F, 0.0F});
        CHECK(desk.frame());
    }
    desk.input.set_orbit_button(false);
    desk.frame();
    const auto after = desk.tablet.symbols(kWindow);
    REQUIRE(after.size() == 1);
    CHECK_THAT(after[0].left_top_px.x - before[0].left_top_px.x, WithinAbs(40.0, 1.0));
    CHECK(after[0].left_top_px.y == before[0].left_top_px.y);
}

TEST_CASE("The chart follows the own aircraft and is drawn again only when it must", "[map]") {
    Desk desk;
    desk.tablet.toggle();
    game::Ownship own;
    own.position_km = halden().centre_km;
    desk.tablet.show(own, {});
    desk.frame();
    static_cast<void>(desk.tablet.chart(kWindow));
    while (!desk.tablet.chart(kWindow)) { // The fine relief arrives.
        desk.frame();
    }
    CHECK(desk.tablet.readout(kWindow));
    CHECK_FALSE(desk.tablet.readout(kWindow));
    own.position_km.x += 5.0;
    desk.tablet.show(own, {});
    desk.frame();
    CHECK_FALSE(desk.tablet.chart(kWindow));
    CHECK(desk.tablet.readout(kWindow));
    own.position_km.x += 30.0; // More than a quarter of its 120 km.
    desk.tablet.show(own, {});
    CHECK(desk.tablet.chart(kWindow));
}

TEST_CASE("Other players appear where they are, in the colour of their side", "[map]") {
    Desk desk;
    desk.tablet.toggle();
    game::Ownship own;
    own.position_km = halden().centre_km;
    const std::vector<game::MapContact> contacts{
        {"VIPER 2", own.position_km + glm::dvec2(10.0, 0.0), 0.0, 12'000.0, game::Side::kBlue},
        {"BANDIT", own.position_km + glm::dvec2(0.0, 20.0), 1.0, 25'000.0, game::Side::kRed},
        {"FAR AWAY", own.position_km + glm::dvec2(300.0, 0.0), 1.0, 25'000.0, game::Side::kRed}};
    desk.tablet.show(own, contacts);
    const auto parts = desk.tablet.symbols(kWindow);
    REQUIRE(parts.size() == 3); // The last one is off the chart.
    CHECK(parts[1].left_top_px.x > parts[0].left_top_px.x);
    CHECK(parts[2].left_top_px.y > parts[0].left_top_px.y);
    const auto mostly_red = [](const core::Image& image) {
        int red = 0;
        int blue = 0;
        for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
            red += image.rgba[i + 3] > 200 && image.rgba[i] > image.rgba[i + 2] + 60 ? 1 : 0;
            blue += image.rgba[i + 3] > 200 && image.rgba[i + 2] > image.rgba[i] + 60 ? 1 : 0;
        }
        return red > blue;
    };
    CHECK_FALSE(mostly_red(parts[1].image));
    CHECK(mostly_red(parts[2].image));
}

TEST_CASE("The diagram comes closer under the mouse and back", "[map]") {
    Desk desk;
    desk.tablet.toggle();
    game::Ownship own;
    own.position_km = world::map_from_field(halden(), {0.0, 900.0});
    desk.tablet.show(own, {});
    desk.shift_m();
    REQUIRE(desk.tablet.page() == MapTablet::Page::kDiagram);
    const auto place = [&] {
        const auto parts = desk.tablet.symbols(kWindow);
        REQUIRE(parts.size() == 1);
        return glm::vec2(parts[0].left_top_px) + static_cast<float>(parts[0].image.width) / 2.0F;
    };
    const glm::vec2 before = place();
    desk.input.set_pointer(before);
    desk.input.add_wheel(5.0F);
    CHECK(desk.frame());
    CHECK(glm::distance(place(), before) < 2.0F); // Pixels are whole.
    desk.input.add_wheel(-9.0F);
    desk.frame();
    CHECK(place() == before);
}

TEST_CASE("A ship on the map has a name but no altitude", "[map][carrier]") {
    Desk desk;
    desk.tablet.toggle();
    game::Ownship own;
    own.position_km = halden().centre_km;
    game::MapContact contact{.callsign = "CVN", .position_km = own.position_km + glm::dvec2(10.0, 10.0)};
    contact.side = game::Side::kBlue;
    const auto lower_lines = [&](bool ship) {
        contact.ship = ship;
        desk.tablet.show(own, {contact});
        const auto parts = desk.tablet.symbols(kWindow);
        REQUIRE(parts.size() == 2);
        const core::Image& image = parts[1].image;
        int drawn = 0; // Right of the symbol, in the line below the name.
        for (std::size_t y = image.height * 6 / 10; y < image.height; ++y) {
            for (std::size_t x = image.width * 7 / 10; x < image.width; ++x) {
                drawn += image.rgba[4 * (y * image.width + x) + 3] > 100 ? 1 : 0;
            }
        }
        return drawn;
    };
    CHECK(lower_lines(false) > 0);
    CHECK(lower_lines(true) == 0);
}
