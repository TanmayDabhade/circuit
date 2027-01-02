#include "engine/net/address.h"
#include "engine/net/client.h"
#include "engine/net/invitation.h"
#include "engine/net/protocol.h"
#include "engine/net/relay.h"
#include "engine/net/track.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <limits>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace circuit;
using namespace circuit::net;
using Catch::Matchers::WithinAbs;

namespace {

constexpr std::uint32_t kToken = 0xC1AC0172;
constexpr Address kRelay{0xC0A80114, kDefaultPort};
constexpr double kEarthM = 6'378'137.0;

State state_at(std::uint32_t step, glm::dvec3 position, glm::vec3 velocity = glm::vec3(0.0F)) {
    State state;
    state.step = step;
    state.position_ecef_m = position;
    state.velocity_ecef_m_s = velocity;
    return state;
}

std::vector<Message> one_of_each() {
    State state = state_at(123456, {kEarthM, 1234.5, -99.25}, {100.0F, -250.5F, 3.0F});
    state.player = 7;
    state.ecef_from_body = glm::quat(0.5F, -0.5F, 0.5F, 0.5F);
    state.levers[State::kElevator] = -1.0F;
    state.levers[State::kNoseWheel] = 1.0F;
    state.levers[State::kGear] = 1.0F;
    state.levers[State::kTrailingFlap] = 1.5F;
    state.on_ground = true;
    state.crashed = true;
    const Profile profile{"VIPER 1", Team::kRed, "f16c", "BHAL", 2};
    Voice voice{3, 4, 500, 65535, true, -32768, 88, {}};
    voice.samples.front() = 1;
    voice.samples.back() = 0xF7;
    return {Hello{kToken, profile, {910, 2}},
            Welcome{300, 15},
            Reject{Refusal::kFull},
            state,
            Roster{5000, {1439, 1}, {{1, profile, 912}, {2, {"ICE", Team::kBlue, "f35a", "RCRA"}, 0}}},
            Say{9, Say::Kind::kLanding, 870, "BHAL"},
            Heard{9},
            Event{77, Event::Kind::kToTeam, 2, Team::kRed, 1, "ICE", "on final"},
            Acknowledge{77},
            Bye{},
            Beacon{kToken, kDefaultPort, 3, "VIPER 1"},
            voice};
}

/// A relay and any number of players, with a network between them that loses, delays and doubles datagrams.
struct Game {
    explicit Game(double loss = 0.0, double jitter_s = 0.0, unsigned seed = 1)
        : loss_(loss), jitter_s_(jitter_s), random_(seed) {}

    Client& join(const std::string& name, Team team = Team::kBlue, std::uint32_t token = kToken) {
        const Address address{0x0A000001, static_cast<std::uint16_t>(1000 + clients.size())};
        return clients
            .emplace(std::piecewise_construct, std::forward_as_tuple(address.port),
                     std::forward_as_tuple(std::vector{kRelay}, token, Profile{name, team, "f16c", "BHAL"},
                                           Conditions{600, 1}, now_s))
            .first->second;
    }
    void run(double seconds) {
        const double end_s = now_s + seconds;
        while (now_s < end_s) {
            now_s += 1.0 / 60.0;
            ++steps;
            std::vector<Datagram> out;
            while (!network.empty() && network.begin()->first <= now_s) {
                const auto [from, sent] = network.begin()->second;
                network.erase(network.begin());
                if (sent.to == kRelay) {
                    if (!relay_gone) {
                        relay.receive(from, sent.bytes, now_s, out);
                    }
                } else if (const auto client = clients.find(sent.to.port); client != clients.end()) {
                    client->second.receive(from, sent.bytes, now_s);
                }
            }
            if (!relay_gone) {
                relay.tick(now_s, out);
            }
            post(kRelay, out);
            for (auto& [port, client] : clients) {
                if (!stalled.contains(port)) {
                    out.clear();
                    client.tick(now_s, out);
                    post({0x0A000001, port}, out);
                }
            }
        }
    }
    void post(const Address& from, const std::vector<Datagram>& out) {
        std::uniform_real_distribution<double> chance(0.0, 1.0);
        for (const Datagram& each : out) {
            for (int copy = 0; copy < (chance(random_) < loss_ / 2.0 ? 2 : 1); ++copy) {
                if (chance(random_) >= loss_) {
                    network.emplace(now_s + 0.02 + jitter_s_ * chance(random_), std::pair{from, each});
                }
            }
        }
    }

    double now_s = 100.0;
    std::uint32_t steps = 0;
    Relay relay{kToken, now_s};
    bool relay_gone = false;
    std::map<std::uint16_t, Client> clients; ///< By port.
    std::set<std::uint16_t> stalled;
    std::multimap<double, std::pair<Address, Datagram>> network;

private:
    double loss_;
    double jitter_s_;
    std::mt19937 random_;
};

} // namespace

TEST_CASE("Every message comes back as it was sent", "[net]") {
    for (const Message& message : one_of_each()) {
        CAPTURE(message.index());
        const Bytes bytes = encode(message);
        CHECK(bytes.size() <= kMaxDatagramBytes);
        CHECK((!std::holds_alternative<State>(message) || bytes.size() == 74)); // As the document says.
        const auto back = decode(bytes);
        REQUIRE(back);
        CHECK(*back == message);
    }
}

TEST_CASE("Damaged messages are refused", "[net]") {
    for (const Message& message : one_of_each()) {
        CAPTURE(message.index());
        const Bytes whole = encode(message);
        for (std::size_t size = 0; size < whole.size(); ++size) {
            CHECK_FALSE(decode(std::span(whole).first(size)));
        }
        Bytes longer = whole;
        longer.push_back(0);
        CHECK_FALSE(decode(longer));
    }
    // Whatever arrives must not do harm; the sanitizers watch.
    std::mt19937 random(7);
    for (int i = 0; i < 20'000; ++i) {
        Bytes noise(random() % 90);
        for (auto& byte : noise) {
            byte = static_cast<std::uint8_t>(random());
        }
        if (noise.size() > 4) {
            noise[0] = 'C';
            noise[1] = 'I';
            noise[2] = kProtocolVersion;
            noise[3] = static_cast<std::uint8_t>(i % 12);
        }
        static_cast<void>(decode(noise));
    }
}

TEST_CASE("Absurd aircraft are refused", "[net]") {
    const State good = state_at(1, {kEarthM, 0.0, 0.0});
    REQUIRE(decode(encode(good)));
    State bad = good;
    bad.position_ecef_m.x = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(decode(encode(bad)));
    bad.position_ecef_m = {1e300, 0.0, 0.0}; // Finite, and beyond what a float can hold: known defect N09.
    CHECK_FALSE(decode(encode(bad)));
    bad.position_ecef_m = glm::dvec3(0.0);
    CHECK_FALSE(decode(encode(bad)));
    bad = good;
    bad.velocity_ecef_m_s.y = std::numeric_limits<float>::infinity();
    CHECK_FALSE(decode(encode(bad)));
    bad = good;
    bad.ecef_from_body = glm::quat(0.0F, 0.0F, 0.0F, 0.0F);
    CHECK_FALSE(decode(encode(bad)));
}

TEST_CASE("Text from others is plain and short", "[net]") {
    CHECK(cleaned("  Ice\n\x1b[31m man \xC3\xA9 ", 24) == "Ice[31m man");
    CHECK(cleaned("ABCDEFGH", 4) == "ABCD");
    CHECK(cleaned("\n\t", 4).empty());
}

TEST_CASE("The largest roster fits into a datagram", "[net]") {
    Roster roster;
    for (std::size_t i = 0; i < kMaxPlayers; ++i) {
        roster.players.push_back({static_cast<std::uint16_t>(i),
                                  {std::string(kMaxNameBytes, 'W'), Team::kRed, std::string(kMaxIdBytes, 'a'),
                                   std::string(kMaxIdBytes, 'B')},
                                  1000});
    }
    const Bytes bytes = encode(roster);
    CHECK(bytes.size() <= kMaxDatagramBytes);
    CHECK(decode(bytes) == Message(roster));
}

TEST_CASE("Addresses are read and written", "[net]") {
    CHECK(to_string({0xC0A80114, 47800}) == "192.168.1.20:47800");
    CHECK(address_from_text("192.168.1.20") == Address{0xC0A80114, kDefaultPort});
    CHECK(address_from_text("127.0.0.1:9") == Address{kLoopbackIp, 9});
    for (const char* const wrong : {"", "1.2.3", "1.2.3.4.5", "1.2.3.256", "1.2.3.4:", "1.2.3.4:0",
                                    "1.2.3.4:65536", "a.b.c.d", "1..3.4", "1.2.3.4 "}) {
        CAPTURE(wrong);
        CHECK_FALSE(address_from_text(wrong));
    }
    for (const char* const inside : {"10.1.2.3", "172.16.0.1", "172.31.255.255", "192.168.0.1", "100.64.0.1",
                                     "100.127.9.9", "169.254.1.1", "127.0.0.1"}) {
        CAPTURE(inside);
        CHECK(is_private(address_from_text(inside)->ip));
    }
    for (const char* const outside :
         {"8.8.8.8", "172.15.0.1", "172.32.0.1", "192.169.0.1", "100.63.0.1", "100.128.0.1"}) {
        CAPTURE(outside);
        CHECK_FALSE(is_private(address_from_text(outside)->ip));
    }
}

TEST_CASE("An invitation survives being copied by hand", "[net]") {
    const Invitation home{kToken, kDefaultPort, 0xC0A80114};
    Invitation open = home;
    open.public_ip = 0xCB007105; // 203.0.113.5, for documentation.
    open.public_port = 50000;
    for (const Invitation& invitation : {home, open}) {
        const std::string code = code_of(invitation);
        CAPTURE(code);
        CHECK(invitation_from_code(code) == invitation);
        std::string sloppy = " ";
        for (const char each : code) {
            sloppy += each == '-'   ? ' '
                      : each == '0' ? 'o'
                      : each == '1' ? 'l'
                                    : static_cast<char>(std::tolower(static_cast<unsigned char>(each)));
        }
        CHECK(invitation_from_code(sloppy + "\n") == invitation);
        // One wrong character never leads to another game.
        for (std::size_t i = 0; i < code.size(); ++i) {
            for (const char wrong : std::string_view("07AKZ")) {
                if (code[i] != '-' && code[i] != wrong) {
                    std::string damaged = code;
                    damaged[i] = wrong;
                    CHECK_FALSE(invitation_from_code(damaged));
                }
            }
        }
        CHECK_FALSE(invitation_from_code(code.substr(0, code.size() - 1)));
        CHECK_FALSE(invitation_from_code(code + "0"));
    }
    CHECK(code_of(home).size() == 20 + 3);
    CHECK(home.addresses() == std::vector<Address>{{0xC0A80114, kDefaultPort}});
    CHECK(open.addresses().size() == 2);
    CHECK_FALSE(invitation_from_code(""));
    CHECK_FALSE(invitation_from_code("HELLO THERE FRIEND"));
}

TEST_CASE("A track joins the states smoothly", "[net]") {
    // A level turn: 250 m/s on a circle of 2000 m, about 3.2 g.
    constexpr double kRadiusM = 2000.0;
    constexpr double kRate = 250.0 / kRadiusM;
    const auto truth = [](double time_s) {
        const double angle = kRate * time_s;
        State state = state_at(0, {kEarthM, kRadiusM * std::sin(angle), kRadiusM * std::cos(angle)},
                               glm::vec3(0.0, 250.0 * std::cos(angle), -250.0 * std::sin(angle)));
        state.step = static_cast<std::uint32_t>(std::lround(time_s * 60.0));
        return state;
    };
    Track track;
    CHECK_FALSE(track.sample(0.0));
    const double flight_s = 0.04;
    for (int i = 0; i <= 40; ++i) { // 20 a second
        const double sent_s = i / 20.0;
        track.add(truth(sent_s), sent_s + flight_s);
        const auto drawn = track.sample(sent_s + flight_s);
        REQUIRE(drawn);
        if (i > 4) {
            const glm::dvec3 wanted = truth(sent_s - Track::kDelayS).position_ecef_m;
            // Hermite error: h^4 / 384 of the fourth derivative, 250 m/s * rate^3 = 0.5 m/s^4: nanometres.
            // The rest is the velocity rounded to a float, below 1e-5 m/s.
            CHECK(glm::length(drawn->position_ecef_m - wanted) < 1e-4);
        }
    }
    // Without news it flies straight on, and then waits.
    const State last = truth(2.0);
    const auto on = track.sample(2.0 + flight_s + Track::kDelayS + 0.3);
    CHECK(glm::length(on->position_ecef_m - last.position_ecef_m) == Catch::Approx(75.0).epsilon(1e-4));
    const auto stopped = track.sample(60.0);
    CHECK(glm::length(stopped->position_ecef_m - last.position_ecef_m) ==
          Catch::Approx(250.0 * Track::kStraightOnS).epsilon(1e-4));
    CHECK_THAT(track.silence_s(60.0), WithinAbs(60.0 - 2.04, 1e-9));
}

TEST_CASE("A track copes with disorder, and with a new start elsewhere", "[net]") {
    Track ordered;
    Track shuffled;
    for (const std::uint32_t step : {3U, 6U, 9U, 12U}) {
        ordered.add(state_at(step, {kEarthM, step * 1.0, 0.0}, {0.0F, 60.0F, 0.0F}), 1.0);
    }
    for (const std::uint32_t step : {12U, 3U, 9U, 3U, 6U, 12U}) {
        shuffled.add(state_at(step, {kEarthM, step * 1.0, 0.0}, {0.0F, 60.0F, 0.0F}), 1.0);
    }
    for (const double now_s : {1.0, 1.02, 1.05, 1.1}) {
        CHECK(shuffled.sample(now_s)->position_ecef_m.y > 2.9);
        CHECK(ordered.sample(now_s)->position_ecef_m.y > 2.9);
    }
    REQUIRE(shuffled.latest() != nullptr);
    CHECK(shuffled.latest()->step == 12);

    // 30 km in a twentieth of a second: it is in one place or in the other, and never between them.
    Track jumping;
    jumping.add(state_at(60, {kEarthM, 0.0, 0.0}), 1.0);
    jumping.add(state_at(63, {kEarthM, 30'000.0, 0.0}), 1.05);
    for (double now_s = 1.0; now_s < 1.3; now_s += 0.005) {
        const double y = jumping.sample(now_s)->position_ecef_m.y;
        CHECK((y == 0.0 || y == 30'000.0));
    }
    CHECK(jumping.sample(1.3)->position_ecef_m.y == 30'000.0);
}

TEST_CASE("A sender that stood still is followed again at once", "[net]") {
    Track track;
    track.add(state_at(60, {kEarthM, 0.0, 0.0}), 1.0);
    // Ten seconds of loading, in which it did not step.
    track.add(state_at(61, {kEarthM, 1.0, 0.0}), 11.0);
    track.add(state_at(64, {kEarthM, 4.0, 0.0}), 11.05);
    CHECK(track.sample(11.05 + Track::kDelayS)->position_ecef_m.y == Catch::Approx(4.0).margin(0.01));
}

TEST_CASE("Players join, see each other and leave", "[net]") {
    Game game;
    Client& ice = game.join("ICE");
    CHECK(ice.status() == Client::Status::kJoining);
    game.run(0.5);
    REQUIRE(ice.status() == Client::Status::kJoined);
    CHECK(ice.slot() == 0);
    CHECK(ice.leads());
    Client& goose = game.join("GOOSE", Team::kRed);
    game.run(0.5);
    REQUIRE(goose.status() == Client::Status::kJoined);
    CHECK(goose.slot() == 1);
    CHECK_FALSE(goose.leads());
    REQUIRE(ice.roster().players.size() == 2);
    CHECK(goose.roster().players == ice.roster().players);
    CHECK(ice.player(goose.id())->profile.team == Team::kRed);
    auto news = ice.take_events();
    REQUIRE(news.size() == 1);
    CHECK(news[0].kind == Event::Kind::kJoined);
    CHECK(news[0].name == "GOOSE");
    CHECK(goose.take_events().empty());

    std::vector<Datagram> out;
    State state = state_at(1, {kEarthM, 5.0, 0.0});
    state.player = goose.id(); // Nobody speaks for somebody else.
    ice.send(state, out);
    game.post({0x0A000001, 1000}, out);
    game.run(0.1);
    REQUIRE(goose.tracks().size() == 1);
    CHECK(goose.tracks().begin()->first == ice.id());
    CHECK(ice.tracks().empty());

    // To the other side, and everybody knows.
    Profile changed = goose.profile();
    changed.team = Team::kBlue;
    goose.set_profile(changed);
    game.run(0.2);
    CHECK(ice.player(goose.id())->profile.team == Team::kBlue);

    out.clear();
    ice.leave(out);
    game.clients.erase(1000);
    game.post({0x0A000001, 1000}, out);
    game.run(0.3);
    CHECK(goose.roster().players.size() == 1);
    CHECK(goose.tracks().empty());
    CHECK(goose.leads());
    news = goose.take_events();
    REQUIRE(news.size() == 1);
    CHECK(news[0].kind == Event::Kind::kLeft);
}

TEST_CASE("The conditions are those of whoever came first", "[net]") {
    Game game;
    Client& first = game.join("ICE");
    game.run(0.2);
    Client& second = game.join("GOOSE");
    second.set_conditions({1260, 0});
    game.run(0.3);
    CHECK(second.roster().conditions == Conditions{600, 1});
    first.set_conditions({1110, 2});
    game.run(0.3);
    CHECK(second.roster().conditions == Conditions{1110, 2});
}

TEST_CASE("Nobody joins without the invitation, or a full game", "[net]") {
    Game game;
    Client& stranger = game.join("X", Team::kBlue, kToken + 1);
    game.run(0.2);
    CHECK(stranger.status() == Client::Status::kRefused);
    CHECK(stranger.refusal() == Refusal::kInvitation);
    CHECK(game.relay.player_count() == 0);
    std::set<int> slots;
    for (std::size_t i = 0; i < kMaxPlayers; ++i) {
        game.join("P" + std::to_string(i));
    }
    game.run(0.3);
    CHECK(game.relay.player_count() == kMaxPlayers);
    for (const auto& [port, client] : game.clients) {
        if (client.status() == Client::Status::kJoined) {
            slots.insert(client.slot()); // Known defect N10: everybody has a place of their own.
        }
    }
    CHECK(slots.size() == kMaxPlayers);
    Client& late = game.join("LATE");
    game.run(0.3);
    CHECK(late.status() == Client::Status::kRefused);
    CHECK(late.refusal() == Refusal::kFull);
}

TEST_CASE("Games of another version are told so", "[net]") {
    Relay relay(kToken, 0.0);
    std::vector<Datagram> out;
    Bytes old = encode(Hello{kToken, {"OLD", Team::kBlue, "f16c", "BHAL"}, {}});
    old[2] = 1;
    relay.receive({1, 1}, old, 0.0, out);
    REQUIRE(out.size() == 1);
    CHECK(decode(out[0].bytes) == Message(Reject{Refusal::kVersion}));
    // The other way round: the refusal of a newer relay is understood, and not answered.
    Bytes newer = encode(Reject{Refusal::kVersion});
    newer[2] = kProtocolVersion + 1;
    Client client({kRelay}, kToken, {}, {}, 0.0);
    client.receive(kRelay, newer, 0.0);
    CHECK(client.status() == Client::Status::kRefused);
    out.clear();
    relay.receive({1, 1}, newer, 0.0, out);
    CHECK(out.empty());
}

TEST_CASE("Messages arrive once and in order through a bad network", "[net]") {
    const double loss = GENERATE(0.0, 0.1, 0.3);
    CAPTURE(loss);
    Game game(loss, 0.15, 42);
    Client& ice = game.join("ICE");
    Client& goose = game.join("GOOSE");
    Client& bandit = game.join("BANDIT", Team::kRed);
    game.run(12.0);
    REQUIRE(ice.status() == Client::Status::kJoined);
    REQUIRE(goose.status() == Client::Status::kJoined);
    REQUIRE(bandit.status() == Client::Status::kJoined);
    goose.take_events();
    bandit.take_events();
    for (int i = 0; i < 12; ++i) {
        ice.say(i % 2 == 0 ? Say::Kind::kToAll : Say::Kind::kToTeam, std::to_string(i));
    }
    ice.say(Say::Kind::kLanding, "BHAL", 912);
    game.run(60.0);
    const auto heard = goose.take_events();
    REQUIRE(heard.size() == 13);
    for (std::size_t i = 0; i < 12; ++i) {
        CHECK(heard[i].text == std::to_string(i));
        CHECK(heard[i].name == "ICE");
    }
    CHECK(heard.back().kind == Event::Kind::kLanding);
    CHECK(heard.back().score == 912);
    CHECK(goose.player(ice.id())->best_score == 912);
    const auto overheard = bandit.take_events(); // Only what was for everybody.
    REQUIRE(overheard.size() == 7);
    CHECK(overheard[1].text == "2");
}

TEST_CASE("Nobody can flood the others", "[net]") {
    Game game;
    Client& ice = game.join("ICE");
    Client& goose = game.join("GOOSE");
    game.run(0.5);
    goose.take_events();
    for (int i = 0; i < 50; ++i) {
        ice.say(Say::Kind::kToAll, "SPAM");
    }
    game.run(4.0);
    CHECK(goose.take_events().size() <= 7); // Five, and one more every two seconds.
}

TEST_CASE("Who loads for long stays, and who vanishes is missed", "[net]") {
    Game game;
    Client& ice = game.join("ICE");
    Client& goose = game.join("GOOSE");
    game.run(0.5);
    const auto id = goose.id();
    game.stalled.insert(1001);
    game.run(15.0);
    CHECK(ice.roster().players.size() == 2);
    game.stalled.clear();
    game.run(2.0);
    CHECK(goose.status() == Client::Status::kJoined);
    CHECK(goose.id() == id);
    game.stalled.insert(1001);
    game.run(Relay::kTimeoutS + 1.0);
    CHECK(ice.roster().players.size() == 1);
    // And back again, with everything that was left to say.
    goose.say(Say::Kind::kToAll, "back");
    game.stalled.clear();
    ice.take_events();
    game.run(2.0);
    CHECK(goose.status() == Client::Status::kJoined);
    CHECK(goose.id() != id);
    const auto news = ice.take_events();
    REQUIRE(news.size() == 2);
    CHECK(news[1].text == "back");
}

TEST_CASE("The end of a game, and a relay that is gone", "[net]") {
    Game game;
    Client& ice = game.join("ICE");
    game.run(0.5);
    SECTION("The host ends it") {
        std::vector<Datagram> out;
        game.relay.close(out);
        game.post(kRelay, out);
        game.run(0.1);
        CHECK(ice.status() == Client::Status::kOver);
    }
    SECTION("It vanishes and comes back") {
        game.relay_gone = true;
        game.run(8.0);
        CHECK(ice.status() == Client::Status::kReconnecting);
        game.relay_gone = false;
        game.run(2.0);
        CHECK(ice.status() == Client::Status::kJoined);
    }
    SECTION("It vanishes for good") {
        game.relay_gone = true;
        game.run(70.0);
        CHECK(ice.status() == Client::Status::kUnreachable);
    }
    SECTION("It never was there") {
        game.relay_gone = true;
        Client& late = game.join("LATE");
        game.run(13.0);
        CHECK(late.status() == Client::Status::kUnreachable);
    }
}

TEST_CASE("Of two addresses the one that answers counts", "[net]") {
    constexpr Address kStranger{0x08080808, 5};
    Client client({kStranger, kRelay}, kToken, {"ICE", Team::kBlue, "f16c", "BHAL"}, {}, 0.0);
    std::vector<Datagram> out;
    client.tick(0.0, out);
    CHECK(out.size() == 2);
    client.receive({1, 2}, encode(Welcome{1, 0}), 0.1); // From somewhere else altogether.
    CHECK(client.status() == Client::Status::kJoining);
    client.receive(kStranger, encode(Reject{}), 0.1);
    CHECK(client.status() == Client::Status::kJoining);
    client.receive(kRelay, encode(Welcome{1, 0}), 0.1);
    CHECK(client.status() == Client::Status::kJoined);
}

TEST_CASE("Everybody agrees on how long the game has gone on", "[net]") {
    Game game(0.1, 0.1, 3);
    Client& ice = game.join("ICE");
    CHECK_FALSE(ice.game_time_s(game.now_s));
    game.run(20.0);
    Client& goose = game.join("GOOSE");
    game.run(20.0);
    REQUIRE(ice.game_time_s(game.now_s));
    REQUIRE(goose.game_time_s(game.now_s));
    // Late by the quickest datagram: 20 ms, a step of waiting and a part of the jitter.
    CHECK_THAT(*ice.game_time_s(game.now_s), WithinAbs(40.0, 0.07));
    CHECK_THAT(*goose.game_time_s(game.now_s), WithinAbs(40.0, 0.07));
}

TEST_CASE("The radio reaches those on its channel and nobody else", "[net][radio]") {
    Game game;
    Client& ice = game.join("ICE");     // Port 1000, blue.
    Client& goose = game.join("GOOSE"); // Blue.
    Client& bandit = game.join("BANDIT", Team::kRed);
    game.run(0.5);
    const auto tune = [&](Client& client, std::uint8_t channel) {
        Profile profile = client.profile();
        profile.channel = channel;
        client.set_profile(profile);
        game.run(0.2);
    };
    const auto speak = [&](std::uint8_t channel) {
        Voice voice{.channel = channel, .burst = 1};
        voice.player = goose.id(); // Nobody speaks for somebody else.
        std::vector<Datagram> out;
        ice.send(voice, out);
        game.post({0x0A000001, 1000}, out);
        game.run(0.1);
        CHECK(ice.take_voices().empty());
        const auto friends = goose.take_voices();
        if (!friends.empty()) {
            CHECK(friends.front().player == ice.id());
        }
        return std::pair{friends.size(), bandit.take_voices().size()};
    };
    CHECK(speak(kSquadChannel) == std::pair<std::size_t, std::size_t>{1, 0});
    tune(ice, 2);
    tune(bandit, 2); // A private channel is for friends on both sides.
    CHECK(ice.player(bandit.id())->profile.channel == 2);
    CHECK(speak(2) == std::pair<std::size_t, std::size_t>{0, 1});
    CHECK(speak(3) == std::pair<std::size_t, std::size_t>{0, 0});
    tune(bandit, kRadioOff);
    CHECK(speak(2) == std::pair<std::size_t, std::size_t>{0, 0});
}

TEST_CASE("Speech takes its share of the network and no more", "[net][radio]") {
    Game game;
    Client& ice = game.join("ICE");
    Client& goose = game.join("GOOSE");
    game.run(0.5);
    std::size_t heard = 0;
    const auto speak = [&](int datagrams_each_tick) {
        heard = 0;
        for (int tick = 0; tick < 100; ++tick) { // 4 s.
            std::vector<Datagram> out;
            for (int i = 0; i < datagrams_each_tick; ++i) {
                ice.send(Voice{}, out);
            }
            game.post({0x0A000001, 1000}, out);
            game.run(kVoiceFrameS);
            heard += goose.take_voices().size();
        }
    };
    speak(1);
    CHECK(heard >= 98); // The last may be on its way.
    speak(10);
    CHECK(heard <= 30 + 30 * 5); // What it may save up, and 30 a second for 4 s and some.
}
