#pragma once

#include "engine/net/address.h"
#include "engine/net/protocol.h"
#include "engine/net/relay.h"
#include "engine/net/track.h"

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace circuit::net {

/// One player's end of a game: joins, stays in touch, and follows the others. Like the relay it does no input
/// or output itself. Times are in seconds on any clock that never goes back.
class Client {
public:
    enum class Status {
        kJoining,
        kJoined,
        kReconnecting, ///< It was joined, and the relay has gone silent.
        kUnreachable,  ///< No answer. Given up, as are the ones below.
        kRefused,      ///< See refusal().
        kOver,         ///< The host has ended the game.
    };

    /// Tries all `relays` and stays with the one that answers first.
    Client(std::vector<Address> relays, std::uint32_t token, Profile profile, Conditions conditions,
           double now_s);

    void receive(const Address& from, std::span<const std::uint8_t> bytes, double now_s);
    /// Once per frame, after everything that arrived. Adds what has to be sent to `out`.
    void tick(double now_s, std::vector<Datagram>& out);
    /// The own aircraft, now.
    void send(const State& state, std::vector<Datagram>& out) const;
    /// A moment of speech. What gets lost stays lost.
    void send(const Voice& voice, std::vector<Datagram>& out) const;
    /// Arrives even if datagrams get lost.
    void say(Say::Kind kind, std::string_view text, int score = 0);
    void leave(std::vector<Datagram>& out) const;

    void set_profile(const Profile& profile);
    void set_conditions(const Conditions& conditions);
    const Profile& profile() const { return profile_; }

    Status status() const { return status_; }
    bool given_up() const { return status_ >= Status::kUnreachable; }
    Refusal refusal() const { return refusal_; }
    std::uint16_t id() const { return id_; }
    std::uint8_t slot() const { return slot_; }
    /// Everybody, this player included. Empty until the relay has sent it.
    const Roster& roster() const { return roster_; }
    /// Of somebody in the roster; null if there is nobody.
    const RosterEntry* player(std::uint16_t id) const;
    /// Whether this player has been in the game longest, so that their conditions count.
    bool leads() const { return !roster_.players.empty() && roster_.players.front().id == id_; }
    /// The aircraft of the others.
    const std::map<std::uint16_t, Track>& tracks() const { return tracks_; }
    /// How long the game has been going on, about the same for everybody. Nothing until the relay has said.
    std::optional<double> game_time_s(double now_s) const;
    /// What has happened since the last call, in order.
    std::vector<Event> take_events();
    /// What was heard on the radio since the last call, as it arrived.
    std::vector<Voice> take_voices();

private:
    void welcome(const Address& from, const Welcome& welcome);
    void update(const Roster& roster, double now_s);

    std::vector<Address> relays_;
    std::uint32_t token_;
    Profile profile_;
    Conditions conditions_;
    Status status_ = Status::kJoining;
    Refusal refusal_ = Refusal::kInvitation;
    std::uint16_t id_ = 0;
    std::uint8_t slot_ = 0;
    double waiting_since_s_;
    std::optional<double> hello_s_; ///< When it was last sent.
    Roster roster_;
    std::optional<double> clock_offset_s_; ///< From the relay's clock to ours, as in Track.
    std::map<std::uint16_t, Track> tracks_;
    std::deque<Say> unheard_;
    std::uint16_t last_serial_ = 0;
    double said_s_ = 0.0;
    std::vector<Event> events_;
    std::vector<Voice> voices_;
    std::uint32_t last_event_ = 0;
    bool acknowledge_ = false;
};

} // namespace circuit::net
