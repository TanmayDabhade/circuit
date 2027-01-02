#include "engine/net/relay.h"

#include <algorithm>
#include <format>
#include <utility>

namespace circuit::net {
namespace {

constexpr double kRosterEveryS = 1.0;
constexpr double kEventsAgainS = 0.4;
constexpr std::size_t kEventsAtOnce = 8;
/// Five lines at once, then one every two seconds.
constexpr double kMostAllowance = 5.0;
constexpr double kAllowancePerS = 0.5;
/// Speech takes 25 a second. After a frame that took a second they come all at once.
constexpr double kMostVoiceAllowance = 30.0;
constexpr double kVoiceAllowancePerS = 30.0;

std::uint8_t free_slot(const auto& players) {
    std::uint8_t slot = 0;
    while (std::ranges::any_of(players, [slot](const auto& each) { return each.slot == slot; })) {
        ++slot;
    }
    return slot;
}

} // namespace

Relay::Player* Relay::find(const Address& address) {
    const auto found = std::ranges::find(players_, address, &Player::address);
    return found == players_.end() ? nullptr : &*found;
}

void Relay::receive(const Address& from, std::span<const std::uint8_t> bytes, double now_s,
                    std::vector<Datagram>& out) {
    if (is_other_version(bytes)) {
        if (!decode(bytes)) { // Not to another refusal, or two relays would go on for ever.
            out.push_back({from, encode(Reject{Refusal::kVersion})});
        }
        return;
    }
    const auto message = decode(bytes);
    if (!message) {
        return;
    }
    if (const auto* const hello = std::get_if<Hello>(&*message)) {
        join(from, *hello, now_s, out);
        return;
    }
    Player* const player = find(from);
    if (player == nullptr) {
        return;
    }
    player->heard_s = now_s;
    if (const auto* const state = std::get_if<State>(&*message)) {
        if (player->last_step && state->step <= *player->last_step) {
            return; // Overtaken.
        }
        player->last_step = state->step;
        State passed = *state;
        passed.player = player->id; // Everybody speaks for themselves only.
        const Bytes encoded = encode(passed);
        for (const Player& other : players_) {
            if (&other != player) {
                out.push_back({other.address, encoded});
            }
        }
    } else if (const auto* const say = std::get_if<Say>(&*message)) {
        pass_on(*player, *say, now_s, out);
    } else if (const auto* const voice = std::get_if<Voice>(&*message)) {
        pass_on(*player, *voice, now_s, out);
    } else if (const auto* const acknowledge = std::get_if<Acknowledge>(&*message)) {
        while (!player->events.empty() && player->events.front().number <= acknowledge->number) {
            player->events.pop_front();
        }
    } else if (std::holds_alternative<Bye>(*message)) {
        leave(static_cast<std::size_t>(player - players_.data()), now_s, out);
    }
}

void Relay::join(const Address& from, const Hello& hello, double now_s, std::vector<Datagram>& out) {
    if (hello.token != token_) {
        out.push_back({from, encode(Reject{Refusal::kInvitation})});
        return;
    }
    Player* player = find(from);
    bool news = false;
    if (player == nullptr) {
        if (players_.size() >= kMaxPlayers) {
            out.push_back({from, encode(Reject{Refusal::kFull})});
            return;
        }
        Player added;
        added.address = from;
        added.id = ++last_id_;
        added.slot = free_slot(players_);
        added.allowance = kMostAllowance;
        added.allowance_s = now_s;
        added.voice_allowance = kMostVoiceAllowance;
        added.voice_allowance_s = now_s;
        added.asked = added.profile = hello.profile;
        players_.push_back(std::move(added));
        player = &players_.back();
        player->profile.name = free_name(*player);
        tell_others(*player, {.kind = Event::Kind::kJoined}, now_s, out);
        news = true;
    }
    if (player->asked != hello.profile) {
        player->asked = player->profile = hello.profile;
        player->profile.name = free_name(*player);
        news = true;
    }
    news = news || player->conditions != hello.conditions;
    player->conditions = hello.conditions;
    player->heard_s = now_s;
    out.push_back({from, encode(Welcome{player->id, player->slot})});
    if (news) {
        send_roster(now_s, out);
    }
}

std::string Relay::free_name(const Player& player) const {
    const std::string wanted = player.asked.name.empty() ? "PILOT" : player.asked.name;
    std::string name = wanted;
    for (int number = 2; std::ranges::any_of(
             players_, [&](const Player& other) { return &other != &player && other.profile.name == name; });
         ++number) {
        const std::string ending = std::format(" ({})", number);
        name = wanted.substr(0, kMaxNameBytes - ending.size()) + ending;
    }
    return name;
}

void Relay::pass_on(Player& from, const Say& say, double now_s, std::vector<Datagram>& out) {
    if (say.serial != from.last_serial) {
        if (say.serial != static_cast<std::uint16_t>(from.last_serial + 1)) {
            return; // One before it is still missing.
        }
        from.allowance =
            std::min(from.allowance + (now_s - from.allowance_s) * kAllowancePerS, kMostAllowance);
        from.allowance_s = now_s;
        if (from.allowance < 1.0) {
            return; // Not confirmed, so it comes again later.
        }
        from.allowance -= 1.0;
        from.last_serial = say.serial;
        Event event{.score = say.score, .text = say.text};
        event.kind = say.kind == Say::Kind::kToAll    ? Event::Kind::kToAll
                     : say.kind == Say::Kind::kToTeam ? Event::Kind::kToTeam
                                                      : Event::Kind::kLanding;
        if (say.kind == Say::Kind::kLanding) {
            event.score = std::min(event.score, static_cast<std::uint16_t>(kMaxScore));
            from.best_score = std::max(from.best_score, event.score);
        }
        tell_others(from, std::move(event), now_s, out);
    }
    out.push_back({from.address, encode(Heard{say.serial})});
}

void Relay::pass_on(Player& from, Voice voice, double now_s, std::vector<Datagram>& out) const {
    from.voice_allowance = std::min(
        from.voice_allowance + (now_s - from.voice_allowance_s) * kVoiceAllowancePerS, kMostVoiceAllowance);
    from.voice_allowance_s = now_s;
    if (from.voice_allowance < 1.0) {
        return;
    }
    from.voice_allowance -= 1.0;
    voice.player = from.id;
    const Bytes encoded = encode(voice);
    for (const Player& other : players_) {
        // The channel is the one that the speaker saw when speaking. Nobody else gets to hear it.
        if (&other != &from && other.profile.channel == voice.channel &&
            (voice.channel != kSquadChannel || other.profile.team == from.profile.team)) {
            out.push_back({other.address, encoded});
        }
    }
}

void Relay::tell(Player& player, Event event, double now_s, std::vector<Datagram>& out) {
    event.number = ++player.last_event;
    out.push_back({player.address, encode(event)});
    player.events.push_back(std::move(event));
    player.events_sent_s = now_s;
}

void Relay::tell_others(const Player& about, Event event, double now_s, std::vector<Datagram>& out) {
    event.player = about.id;
    event.team = about.profile.team;
    event.name = about.profile.name;
    for (Player& other : players_) {
        if (&other != &about &&
            (event.kind != Event::Kind::kToTeam || other.profile.team == about.profile.team)) {
            tell(other, event, now_s, out);
        }
    }
}

void Relay::leave(std::size_t index, double now_s, std::vector<Datagram>& out) {
    tell_others(players_[index], {.kind = Event::Kind::kLeft}, now_s, out);
    players_.erase(players_.begin() + static_cast<std::ptrdiff_t>(index));
    send_roster(now_s, out);
}

void Relay::send_roster(double now_s, std::vector<Datagram>& out) {
    if (players_.empty()) {
        return;
    }
    Roster roster;
    roster.clock_ms = static_cast<std::uint32_t>((now_s - began_s_) * 1000.0);
    roster.conditions = players_.front().conditions;
    roster.players.reserve(players_.size());
    for (const Player& player : players_) {
        roster.players.push_back({player.id, player.profile, player.best_score});
    }
    const Bytes encoded = encode(roster);
    for (const Player& player : players_) {
        out.push_back({player.address, encoded});
    }
}

void Relay::tick(double now_s, std::vector<Datagram>& out) {
    for (std::size_t i = players_.size(); i-- > 0;) {
        if (now_s - players_[i].heard_s > kTimeoutS) {
            leave(i, now_s, out);
        }
    }
    for (Player& player : players_) {
        if (!player.events.empty() && now_s - player.events_sent_s >= kEventsAgainS) {
            for (std::size_t i = 0; i < std::min(player.events.size(), kEventsAtOnce); ++i) {
                out.push_back({player.address, encode(player.events[i])});
            }
            player.events_sent_s = now_s;
        }
    }
    if (now_s - roster_sent_s_ >= kRosterEveryS) {
        roster_sent_s_ = now_s;
        send_roster(now_s, out);
    }
}

void Relay::close(std::vector<Datagram>& out) {
    for (const Player& player : players_) {
        out.push_back({player.address, encode(Bye{})});
    }
    players_.clear();
}

} // namespace circuit::net
