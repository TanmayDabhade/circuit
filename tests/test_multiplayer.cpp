#include "engine/net/relay_host.h"
#include "engine/net/udp_socket.h"
#include "game/multiplayer.h"
#include "game/online_view.h"
#include "game/text_entry.h"

#include <array>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <filesystem>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <thread>
#include <vector>

using namespace circuit;
using game::Multiplayer;
using net::Team;

namespace {

constexpr double kEquatorM = 6'378'137.0;

/// Sockets need real time, but only as much as it takes. The limit is for a computer that is very busy.
bool soon(const std::function<bool()>& done) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!done()) {
        if (std::chrono::steady_clock::now() > end) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}

const std::vector<world::Airfield>& airfields() {
    static const auto world =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets" / "world");
    return world.value().airfields();
}

/// Above 10 degrees east on the equator, flying north.
game::OtherPilot flying(const std::string& name, glm::dvec3 local_m, glm::dvec3 velocity_m_s) {
    const simulation::LocalFrame here({0.0, glm::radians(10.0), 1000.0});
    game::OtherPilot pilot;
    pilot.name = name;
    pilot.state.position_ecef_m = here.position_to_ecef(local_m);
    pilot.state.velocity_ecef_m_s = here.vector_to_ecef(velocity_m_s);
    pilot.state.ecef_from_body = here.ecef_from_local();
    pilot.state.on_ground = false;
    return pilot;
}

} // namespace

TEST_CASE("Datagrams go from one socket to another", "[multiplayer]") {
    const auto a = net::UdpSocket::open(0);
    const auto b = net::UdpSocket::open(0);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a.value().port() != b.value().port());
    std::array<std::uint8_t, 16> buffer{};
    CHECK_FALSE(b.value().receive(buffer));
    const std::array<std::uint8_t, 3> sent{1, 2, 3};
    a.value().send({net::kLoopbackIp, b.value().port()}, sent);
    std::optional<net::UdpSocket::Received> got;
    REQUIRE(soon([&] { return (got = b.value().receive(buffer)).has_value(); }));
    CHECK(got->size == 3);
    CHECK(got->from == net::Address{net::kLoopbackIp, a.value().port()});
    CHECK(buffer[2] == 3);
    // Nobody is there: what comes back must not look like a datagram.
    a.value().send({net::kLoopbackIp, 1}, sent);
    b.value().send({net::kLoopbackIp, a.value().port()}, sent);
    CHECK(soon([&] { return a.value().receive(buffer).has_value(); }));
}

TEST_CASE("Two players meet over the network of this computer", "[multiplayer]") {
    Multiplayer host;
    host.host({"ICE", Team::kBlue, "f16c", "BHAL"}, {600, 1}, {});
    REQUIRE(host.active());
    CHECK(host.hosting());
    REQUIRE(soon([&] {
        host.update();
        return host.joined() && host.client()->roster().players.size() == 1;
    }));
    // The code leads to this computer's address, which a container may not have: then there is none.
    Multiplayer friend_;
    if (host.code().empty()) {
        SKIP("This computer has no network");
    }
    friend_.join(host.code(), {"ICE", Team::kRed, "f22a", "RVOL"}, {700, 0});
    REQUIRE(soon([&] {
        host.update();
        friend_.update();
        return friend_.joined() && friend_.client()->roster().players.size() == 2 && !host.news().empty();
    }));
    CHECK(friend_.client()->roster().conditions.local_time_min == 600);
    CHECK(friend_.client()->player(friend_.client()->id())->profile.name == "ICE (2)");
    CHECK(host.news().back().text == "ICE (2) joined the red team");

    simulation::AircraftState state;
    state.position_ecef_m = {kEquatorM + 1000.0, 0.0, 0.0};
    state.gear_extension = 1.0;
    REQUIRE(soon([&] {
        host.fly(state, 0.0, false, 1);
        host.update();
        friend_.update();
        return !friend_.pilots().empty();
    }));
    const game::OtherPilot seen = friend_.pilots().front();
    CHECK(seen.name == "ICE");
    CHECK(seen.aircraft == "f16c");
    CHECK(seen.state.gear_extension == 1.0);
    CHECK(glm::distance(seen.state.position_ecef_m, state.position_ecef_m) < 1e-6);

    friend_.say(net::Say::Kind::kToAll, "on final");
    CHECK(friend_.news().back().text == "ICE (2): on final");
    REQUIRE(soon([&] {
        host.update();
        friend_.update();
        return host.news().back().text == "ICE (2): on final";
    }));
    host.leave();
    REQUIRE(soon([&] {
        friend_.update();
        return !friend_.active();
    }));
    CHECK(friend_.trouble());
    CHECK(friend_.status() == "The host has ended the game");
}

TEST_CASE("A damaged invitation is explained", "[multiplayer]") {
    Multiplayer player;
    player.join("", {}, {});
    CHECK(player.trouble());
    player.join("ABCDE-FGHJK", {}, {});
    CHECK(player.trouble());
    CHECK_FALSE(player.active());
    player.leave();
    CHECK_FALSE(player.trouble());
}

TEST_CASE("Games in the network are listed while they last", "[multiplayer]") {
    net::NearbyGames nearby;
    const auto beacon = net::encode(net::Beacon{7, 47800, 2, "ICE"});
    nearby.hear({0x0A000005, 50000}, beacon, 0.0);
    nearby.hear({0x0A000105, 50000}, beacon, 0.1); // By its other network card.
    nearby.hear({0x0A000006, 50000}, net::encode(net::Bye{}), 0.1);
    REQUIRE(nearby.games(1.0).size() == 1);
    CHECK(nearby.games(1.0)[0].address == net::Address{0x0A000005, 47800});
    CHECK(nearby.games(10.0).empty());
}

TEST_CASE("An aircraft looks the same after the journey", "[multiplayer]") {
    simulation::AircraftState state;
    state.position_ecef_m = {kEquatorM, 12.25, -3.5};
    state.velocity_ecef_m_s = {1.0, 200.0, -3.0};
    state.ecef_from_body = glm::normalize(glm::dquat(0.5, 0.1, -0.7, 0.2));
    state.elevator = -0.5;
    state.trailing_edge_flap_rad = glm::radians(20.0);
    state.leading_edge_flap_rad = glm::radians(25.0);
    state.hook = 1.0;
    state.on_ground = true;
    const auto message = net::decode(net::encode(game::to_net(state, 0.5, true, 9)));
    REQUIRE(message);
    const auto& sent = std::get<net::State>(*message);
    CHECK(sent.crashed);
    CHECK(sent.step == 9);
    const auto back = game::from_net(sent);
    CHECK(back.position_ecef_m == state.position_ecef_m);
    CHECK(glm::distance(back.velocity_ecef_m_s, state.velocity_ecef_m_s) < 1e-4);
    CHECK(std::abs(glm::dot(back.ecef_from_body, state.ecef_from_body)) > 1.0 - 1e-12);
    // Half of a 254th of the range: 2 for the stick, 1.5 rad for flaps, 1 for the rest.
    CHECK(std::abs(back.elevator - state.elevator) <= 1.0 / 254.0);
    CHECK(std::abs(back.trailing_edge_flap_rad - state.trailing_edge_flap_rad) <= 0.75 / 254.0);
    CHECK(std::abs(back.leading_edge_flap_rad - state.leading_edge_flap_rad) <= 0.75 / 254.0);
    CHECK(back.aileron == 0.0);
    CHECK(back.hook == 1.0);
    CHECK(back.on_ground);
}

TEST_CASE("A new player flies with friends and not from the other side", "[multiplayer]") {
    net::Roster roster;
    const auto choose = [&](Team team, std::string_view from) {
        const auto index = game::airfield_for(team, from, roster, 1, airfields());
        return index ? airfields()[*index].ident : std::string("stay");
    };
    CHECK(choose(Team::kBlue, "BHAL") == "stay");
    CHECK(choose(Team::kBlue, "NMER") == "stay"); // Neutral.
    const std::string own = choose(Team::kRed, "BHAL");
    CHECK(own != "stay");
    CHECK(own.front() != 'B');
    roster.players = {{1, {"ME", Team::kRed, "f16c", "BHAL"}, 0},
                      {2, {"FOE", Team::kBlue, "f16c", "BSTR"}, 0},
                      {3, {"FRIEND", Team::kRed, "f16c", "RPOL"}, 0}};
    CHECK(choose(Team::kRed, "BHAL") == "RPOL");
    CHECK(choose(Team::kRed, "RPOL") == "stay");
    CHECK(choose(Team::kBlue, "BHAL") == "BSTR");
    roster.players[2].profile.airport = "XXXX"; // Of another world.
    CHECK(choose(Team::kRed, "NMER") == "stay");
}

TEST_CASE("Traffic is called out when it will come close", "[multiplayer]") {
    const auto own = flying("ME", {0.0, 0.0, 0.0}, {0.0, 0.0, -100.0}).state;
    const auto warning = [&](glm::dvec3 at, glm::dvec3 velocity) {
        return game::traffic_warning(own, std::vector{flying("GOOSE", at, velocity)});
    };
    CHECK(warning({0.0, 0.0, -3000.0}, {0.0, 0.0, 100.0}) == "Traffic, GOOSE, 12 o'clock");
    CHECK(warning({2000.0, 0.0, -2000.0}, {-100.0, 0.0, 0.0}) == "Traffic, GOOSE, 2 o'clock");
    CHECK(warning({-2000.0, 50.0, 0.0}, {100.0, 0.0, -100.0}) == "Traffic, GOOSE, 9 o'clock");
    CHECK_FALSE(warning({0.0, 200.0, -3000.0}, {0.0, 0.0, 100.0})); // Above.
    CHECK_FALSE(warning({400.0, 0.0, -3000.0}, {0.0, 0.0, 100.0})); // Beside.
    CHECK_FALSE(warning({0.0, 0.0, -6000.0}, {0.0, 0.0, 100.0}));   // In 30 s.
    CHECK_FALSE(warning({0.0, 0.0, 3000.0}, {0.0, 0.0, 100.0}));    // Going away.
    CHECK_FALSE(warning({50.0, 0.0, -40.0}, {0.0, 0.0, -95.0}));    // In formation.
}

TEST_CASE("Names are over the aircraft", "[multiplayer]") {
    rendering::CameraView camera{}; // At the origin, looking north.
    camera.render_from_camera = glm::dmat4(1.0);
    camera.vertical_fov_rad = glm::radians(90.0);
    constexpr glm::uvec2 kWindow{1000, 800};
    const auto ahead = game::in_window({0.0, 0.0, -100.0}, camera, kWindow);
    REQUIRE(ahead);
    CHECK(*ahead == glm::vec2(500.0F, 400.0F));
    // At 90 degrees from top to bottom, half the height is as far as the distance.
    const auto up_right = game::in_window({50.0, 50.0, -100.0}, camera, kWindow);
    REQUIRE(up_right);
    CHECK(glm::distance(*up_right, glm::vec2(700.0F, 200.0F)) < 1e-3F);
    CHECK_FALSE(game::in_window({0.0, 0.0, 100.0}, camera, kWindow));
    CHECK_FALSE(game::in_window({0.0, 101.0, -100.0}, camera, kWindow));
    const auto pilot = flying("GOOSE", {}, {});
    CHECK(game::tag_text(pilot, "F-16C", 423.0) == "GOOSE  F-16C  420 M");
    CHECK(game::tag_text(pilot, "F-16C", 18'520.0) == "GOOSE  F-16C  10.0 NM");
}

TEST_CASE("The overlay always has as many panels, inside the window", "[multiplayer]") {
    game::OnlineOverlay overlay;
    const glm::uvec2 window = GENERATE(glm::uvec2(1280, 800), glm::uvec2(640, 480), glm::uvec2(3840, 2160));
    const auto empty = game::online_panels(overlay, window);
    REQUIRE(empty.size() == game::kOnlinePanels);
    for (const auto& panel : empty) {
        CHECK(panel.elements.empty());
    }
    overlay.tags.resize(40, {{100.0F, 100.0F}, "GOOSE", Team::kRed});
    overlay.news.resize(30, {std::string(net::kMaxTextBytes, 'W')});
    overlay.typed = "hello";
    overlay.show_roster = true;
    overlay.radio.emplace();
    for (int i = 0; i < static_cast<int>(net::kMaxPlayers); ++i) {
        overlay.roster.players.push_back(
            {static_cast<std::uint16_t>(i), {"ICE", Team::kBlue, "f16c", "BHAL"}, 0});
    }
    const auto full = game::online_panels(overlay, window);
    REQUIRE(full.size() == game::kOnlinePanels);
    for (std::size_t i = net::kMaxPlayers - 1; i < full.size(); ++i) {
        CHECK_FALSE(full[i].elements.empty());
        CHECK(full[i].left_top_px.x >= 0);
        CHECK(full[i].left_top_px.y >= 0);
        CHECK(full[i].left_top_px.x + static_cast<int>(full[i].size_px.x) <= static_cast<int>(window.x));
        CHECK(full[i].left_top_px.y + static_cast<int>(full[i].size_px.y) <= static_cast<int>(window.y));
    }
}

TEST_CASE("Two players talk over the network of this computer", "[multiplayer][radio]") {
    Multiplayer host;
    Multiplayer guest;
    host.host({"ICE", Team::kBlue, "f16c", "BHAL"}, {600, 1}, {});
    REQUIRE(host.active());
    if (host.code().empty()) {
        SKIP("This computer has no network");
    }
    guest.join(host.code(), {"GOOSE", Team::kBlue, "f18c", "BHAL"}, {600, 1});
    REQUIRE(soon([&] {
        host.update();
        guest.update();
        return guest.joined() && guest.client()->roster().players.size() == 2;
    }));
    net::Voice voice{.channel = net::kSquadChannel, .burst = 5, .sequence = 3};
    voice.samples.fill(0x17);
    host.talk(std::array{voice});
    std::vector<net::Voice> heard;
    REQUIRE(soon([&] {
        guest.update();
        heard = guest.take_voices();
        return !heard.empty();
    }));
    voice.player = host.client()->id();
    CHECK(heard.front() == voice);
    CHECK(guest.take_voices().empty());
    // Outside a game nothing happens.
    Multiplayer alone;
    alone.talk(std::array{voice});
    CHECK(alone.take_voices().empty());
    alone.tune(3);
    CHECK(alone.channel() == 3);
}

TEST_CASE("Writing a line", "[multiplayer]") {
    std::string line;
    game::type_into(line, "Hallo\b\b\x1b\xC3\xA9 o", 7);
    CHECK(line == "Hal o");
    game::type_into(line, "12345", 7);
    CHECK(line == "Hal o12");
    game::type_into(line, "\b\b\b\b\b\b\b\b\b", 7);
    CHECK(line.empty());
}

TEST_CASE("A port forwarded by hand gets into the invitation") {
    game::Multiplayer host;
    const net::Address outside{0xCB007107, 50001}; // 203.0.113.7, kept for documentation by RFC 5737.
    host.host({"ICE", net::Team::kBlue, "f16c", "BHAL"}, {600, 1}, {.routers = {}, .address = outside});
    const auto invitation = net::invitation_from_code(host.code());
    REQUIRE(invitation);
    CHECK(invitation->public_ip == outside.ip);
    CHECK(invitation->public_port == outside.port);
    CHECK_FALSE(host.router());
}
