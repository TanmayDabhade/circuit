#include "engine/net/client.h"

#include <algorithm>
#include <utility>

namespace circuit::net {
namespace {

constexpr double kHelloEveryS = 1.0;
constexpr double kSayAgainS = 0.4;
constexpr double kSilentS = 5.0; ///< The relay speaks every second.
constexpr double kGiveUpJoiningS = 12.0;
constexpr double kGiveUpReconnectingS = 60.0;
constexpr std::size_t kVoicesKept = 100; ///< While nobody listens, as when a flight loads.

} // namespace

Client::Client(std::vector<Address> relays, std::uint32_t token, Profile profile, Conditions conditions,
               double now_s)
    : relays_(std::move(relays)), token_(token), profile_(std::move(profile)), conditions_(conditions),
      waiting_since_s_(now_s) {}

void Client::receive(const Address& from, std::span<const std::uint8_t> bytes, double now_s) {
    if (given_up() || std::ranges::find(relays_, from) == relays_.end()) {
        return;
    }
    auto message = decode(bytes);
    if (!message) {
        return;
    }
    if (const auto* const answer = std::get_if<Welcome>(&*message)) {
        waiting_since_s_ = now_s;
        welcome(from, *answer);
        return;
    }
    if (const auto* const reject = std::get_if<Reject>(&*message)) {
        // Of several addresses one may lead to a stranger's game.
        std::erase(relays_, from);
        if (relays_.empty()) {
            status_ = Status::kRefused;
            refusal_ = reject->reason;
        }
        return;
    }
    if (status_ == Status::kJoining) {
        return;
    }
    waiting_since_s_ = now_s;
    status_ = Status::kJoined;
    if (const auto* const state = std::get_if<State>(&*message)) {
        if (state->player != id_ && player(state->player) != nullptr) {
            tracks_[state->player].add(*state, now_s);
        }
    } else if (const auto* const roster = std::get_if<Roster>(&*message)) {
        update(*roster, now_s);
    } else if (const auto* const heard = std::get_if<Heard>(&*message)) {
        if (!unheard_.empty() && unheard_.front().serial == heard->serial) {
            unheard_.pop_front();
            said_s_ = now_s - kSayAgainS; // The next one at once.
        }
    } else if (const auto* const voice = std::get_if<Voice>(&*message)) {
        // The relay may not know yet that the channel was changed.
        if (voice->channel == profile_.channel && player(voice->player) != nullptr &&
            voices_.size() < kVoicesKept) {
            voices_.push_back(*voice);
        }
    } else if (auto* const event = std::get_if<Event>(&*message)) {
        acknowledge_ = true; // Also for an old one: then the confirmation was lost.
        if (event->number == last_event_ + 1) {
            last_event_ = event->number;
            events_.push_back(std::move(*event));
        }
    } else if (std::holds_alternative<Bye>(*message)) {
        status_ = Status::kOver;
        tracks_.clear();
        roster_ = {};
    }
}

void Client::welcome(const Address& from, const Welcome& welcome) {
    relays_ = {from};
    status_ = Status::kJoined;
    if (welcome.id == id_) {
        return;
    }
    // New to the relay, perhaps again, after it had given this player up.
    id_ = welcome.id;
    slot_ = welcome.slot;
    last_event_ = 0;
    last_serial_ = 0;
    for (Say& each : unheard_) {
        each.serial = ++last_serial_;
    }
}

void Client::update(const Roster& roster, double now_s) {
    roster_ = roster;
    std::erase_if(tracks_, [this](const auto& each) { return player(each.first) == nullptr; });
    const double offset_s = now_s - static_cast<double>(roster.clock_ms) / 1000.0;
    // The quickest datagram is the one that tells the time best.
    clock_offset_s_ = clock_offset_s_ ? std::min(*clock_offset_s_, offset_s) : offset_s;
}

void Client::tick(double now_s, std::vector<Datagram>& out) {
    if (given_up()) {
        return;
    }
    const double waiting_s = now_s - waiting_since_s_;
    if (status_ == Status::kJoined && waiting_s > kSilentS) {
        status_ = Status::kReconnecting;
    }
    if (waiting_s > (status_ == Status::kJoining ? kGiveUpJoiningS : kGiveUpReconnectingS)) {
        status_ = Status::kUnreachable;
        tracks_.clear();
        roster_ = {};
        return;
    }
    if (!hello_s_ || now_s - *hello_s_ >= kHelloEveryS) {
        hello_s_ = now_s;
        const Bytes hello = encode(Hello{token_, profile_, conditions_});
        for (const Address& relay : relays_) {
            out.push_back({relay, hello});
        }
    }
    if (status_ == Status::kJoining) {
        return;
    }
    const Address& relay = relays_.front();
    if (acknowledge_) {
        acknowledge_ = false;
        out.push_back({relay, encode(Acknowledge{last_event_})});
    }
    if (!unheard_.empty() && now_s - said_s_ >= kSayAgainS) {
        said_s_ = now_s;
        out.push_back({relay, encode(unheard_.front())});
    }
}

void Client::send(const State& state, std::vector<Datagram>& out) const {
    if (status_ == Status::kJoined) {
        out.push_back({relays_.front(), encode(state)});
    }
}

void Client::send(const Voice& voice, std::vector<Datagram>& out) const {
    if (status_ == Status::kJoined) {
        out.push_back({relays_.front(), encode(voice)});
    }
}

void Client::say(Say::Kind kind, std::string_view text, int score) {
    unheard_.push_back({++last_serial_, kind, static_cast<std::uint16_t>(std::clamp(score, 0, kMaxScore)),
                        cleaned(text, kMaxTextBytes)});
}

void Client::leave(std::vector<Datagram>& out) const {
    if (status_ == Status::kJoined || status_ == Status::kReconnecting) {
        out.push_back({relays_.front(), encode(Bye{})});
    }
}

void Client::set_profile(const Profile& profile) {
    if (profile != profile_) {
        profile_ = profile;
        hello_s_.reset(); // At once.
    }
}

void Client::set_conditions(const Conditions& conditions) {
    if (conditions != conditions_) {
        conditions_ = conditions;
        hello_s_.reset();
    }
}

const RosterEntry* Client::player(std::uint16_t id) const {
    const auto found = std::ranges::find(roster_.players, id, &RosterEntry::id);
    return found == roster_.players.end() ? nullptr : &*found;
}

std::optional<double> Client::game_time_s(double now_s) const {
    return clock_offset_s_ ? std::optional(now_s - *clock_offset_s_) : std::nullopt;
}

std::vector<Event> Client::take_events() {
    return std::exchange(events_, {});
}

std::vector<Voice> Client::take_voices() {
    return std::exchange(voices_, {});
}

} // namespace circuit::net
