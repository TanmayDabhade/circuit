#pragma once

#include "engine/net/address.h"
#include "engine/net/protocol.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace circuit::net {

struct Datagram {
    Address to;
    Bytes bytes;
};

/// The middle of a game: knows who is in it and passes on what they send. Everybody flies their own aircraft;
/// the relay judges nothing. It does no input or output itself, so it runs in a hosting game, in a server
/// without a window and in tests. Times are in seconds on any clock that never goes back.
class Relay {
public:
    static constexpr double kTimeoutS = 20.0; ///< Longer than a slow computer takes to load a flight.

    Relay(std::uint32_t token, double now_s) : token_(token), began_s_(now_s) {}

    /// Both add what has to be sent to `out`.
    void receive(const Address& from, std::span<const std::uint8_t> bytes, double now_s,
                 std::vector<Datagram>& out);
    /// Several times a second.
    void tick(double now_s, std::vector<Datagram>& out);
    /// Tells everybody that the game is over.
    void close(std::vector<Datagram>& out);

    std::size_t player_count() const { return players_.size(); }

private:
    struct Player {
        Address address;
        std::uint16_t id = 0;
        std::uint8_t slot = 0;
        Profile asked;   ///< As it came.
        Profile profile; ///< With a name that nobody else has.
        Conditions conditions;
        std::uint16_t best_score = 0;
        double heard_s = 0.0;
        std::optional<std::uint32_t> last_step;
        std::uint16_t last_serial = 0; ///< Of the last Say that was passed on.
        double allowance = 0.0;        ///< How much may be said at once.
        double allowance_s = 0.0;      ///< When that was.
        double voice_allowance = 0.0;  ///< The same for speech, in datagrams.
        double voice_allowance_s = 0.0;
        std::deque<Event> events; ///< Sent and not confirmed yet.
        std::uint32_t last_event = 0;
        double events_sent_s = 0.0;
    };

    Player* find(const Address& address);
    void join(const Address& from, const Hello& hello, double now_s, std::vector<Datagram>& out);
    std::string free_name(const Player& player) const;
    void pass_on(Player& from, const Say& say, double now_s, std::vector<Datagram>& out);
    void pass_on(Player& from, Voice voice, double now_s, std::vector<Datagram>& out) const;
    void tell(Player& player, Event event, double now_s, std::vector<Datagram>& out);
    void tell_others(const Player& about, Event event, double now_s, std::vector<Datagram>& out);
    void leave(std::size_t index, double now_s, std::vector<Datagram>& out);
    void send_roster(double now_s, std::vector<Datagram>& out);

    std::uint32_t token_;
    double began_s_;
    std::vector<Player> players_; ///< In the order in which they came.
    std::uint16_t last_id_ = 0;
    double roster_sent_s_ = 0.0;
};

} // namespace circuit::net
