#include "game/radio_panel.h"

#include "game/hud.h"
#include "game/theme.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <string_view>

namespace circuit::game {
namespace {

using namespace theme;

// In heights of a capital. As wide as the round map above it.
constexpr float kWidth = 16.0F;
constexpr float kFirst = 2.1F; ///< The first channel's line.
constexpr float kRow = 1.55F;
constexpr float kNames = 6.2F; ///< Where the pilots' names begin.
constexpr float kSize = 0.72F;
constexpr int kChannels = net::kRadioOff + 1;

} // namespace

std::string channel_name(std::uint8_t channel) {
    if (channel == net::kSquadChannel) {
        return "SQUAD";
    }
    return channel >= net::kRadioOff ? "OFF" : std::format("PRIVATE {}", channel);
}

std::uint8_t next_channel(std::uint8_t channel) {
    return channel >= net::kRadioOff ? net::kSquadChannel : static_cast<std::uint8_t>(channel + 1);
}

UiPanel radio_panel(const RadioView& radio, const net::Roster& roster, std::uint16_t own_id,
                    glm::uvec2 window_px) {
    const float capital = hud_capital_px(window_px);
    const float size = kSize * capital;
    UiPanel panel;
    panel.left_top_px = glm::ivec2(glm::floor(radio.left_top_px));
    panel.size_px = glm::uvec2(
        glm::ceil(capital * glm::vec2(kWidth, kFirst + kRow * static_cast<float>(kChannels) + 0.3F)));
    const float right = static_cast<float>(panel.size_px.x);
    panel.fill_round({0.0F, 0.0F}, glm::vec2(panel.size_px), 0.4F * capital, kOverlay);
    panel.text({0.6F * capital, 0.7F * capital}, size, "RADIO", kText, Weight::kStrong);
    if (radio.talking) {
        // In steps, so that it is not painted anew for every breath.
        const float level = std::round(std::clamp(radio.level, 0.0F, 1.0F) * 8.0F) / 8.0F;
        const glm::vec2 from(kNames * capital, 0.85F * capital);
        const glm::vec2 to(right - 0.6F * capital, 1.3F * capital);
        panel.fill(from, to, kField);
        panel.fill(from, {from.x + level * (to.x - from.x), to.y}, kGo);
    } else {
        panel.text_right({right - 0.6F * capital, 0.7F * capital}, size, "C: talk  L: channel", kQuiet);
    }

    const net::RosterEntry* self = nullptr;
    for (const net::RosterEntry& each : roster.players) {
        self = each.id == own_id ? &each : self;
    }
    for (int i = 0; i < kChannels; ++i) {
        const auto channel = static_cast<std::uint8_t>(i);
        const float top = (kFirst + kRow * static_cast<float>(i)) * capital;
        const float line = top + (kRow - kSize) / 2.0F * capital;
        const bool tuned = channel == radio.channel;
        if (tuned) {
            panel.fill_round({0.25F * capital, top}, {right - 0.25F * capital, top + kRow * capital},
                             0.25F * capital, kFocus);
        }
        panel.text({0.6F * capital, line}, size, channel_name(channel), tuned ? kText : kQuiet,
                   tuned ? Weight::kStrong : Weight::kRegular);
        if (channel == net::kRadioOff) {
            continue;
        }
        struct Pilot {
            std::string_view name;
            bool speaks = false;
        };
        std::vector<Pilot> pilots;
        for (const net::RosterEntry& each : roster.players) {
            const bool own = each.id == own_id;
            // One's own choice shows at once, before the relay knows.
            const bool here = own ? tuned : each.profile.channel == channel;
            const bool same_side = self == nullptr || each.profile.team == self->profile.team;
            if (here && (channel != net::kSquadChannel || same_side)) {
                pilots.push_back({each.profile.name,
                                  own ? radio.talking
                                      : std::ranges::find(radio.speakers, each.id) != radio.speakers.end()});
            }
        }
        // There may be no room for all, but for those who speak.
        std::ranges::stable_partition(pilots, &Pilot::speaks);
        float left = kNames * capital;
        int left_out = 0;
        for (const Pilot& pilot : pilots) {
            const float width = print_width_px(pilot.name, size);
            if (left_out > 0 || left + width > right - 1.8F * capital) {
                ++left_out;
                continue;
            }
            if (pilot.speaks) {
                panel.fill_round({left - 0.2F * capital, top + 0.15F * capital},
                                 {left + width + 0.2F * capital, top + (kRow - 0.15F) * capital},
                                 0.2F * capital, kGo);
            }
            panel.text({left, line}, size, pilot.name, pilot.speaks ? kInk : tuned ? kText : kQuiet);
            left += width + 0.7F * capital;
        }
        if (left_out > 0) {
            panel.text_right({right - 0.5F * capital, line}, size, std::format("+{}", left_out), kQuiet);
        }
    }
    return panel;
}

std::optional<std::uint8_t> channel_at(const RadioView& radio, glm::vec2 pointer_px, glm::uvec2 window_px) {
    const glm::vec2 at = (pointer_px - glm::floor(radio.left_top_px)) / hud_capital_px(window_px);
    const float row = std::floor((at.y - kFirst) / kRow);
    if (at.x < 0.0F || at.x > kWidth || row < 0.0F || row >= static_cast<float>(kChannels)) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(row);
}

} // namespace circuit::game
