#pragma once

#include "engine/platform/voice_audio.h"
#include "game/multiplayer.h"
#include "game/radio_panel.h"
#include "game/voice_radio.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>
#include <string>

namespace circuit::game {

/// Speaking and hearing in a flight with others. The microphone opens when the key is first pressed, so
/// nobody is asked about it, and nothing records, before that.
class VoiceLink {
public:
    /// `microphone` as in Settings.
    explicit VoiceLink(std::string microphone);

    /// Once per frame, with the time since the last one. Returns what the player has to know, if anything.
    std::string update(Multiplayer& multiplayer, bool key_down, double volume, double frame_s);
    RadioView view(const Multiplayer& multiplayer, glm::vec2 left_top_px) const;
    /// Whether somebody speaks.
    bool hears() const { return !receiver_.speakers().empty(); }

private:
    void hear(Multiplayer& multiplayer, double volume, double frame_s);

    std::string microphone_name_;
    std::optional<platform::Microphone> microphone_;
    bool failed_ = false;
    double silent_s_ = 0.0; ///< The key was down, and nothing came.
    VoiceSender sender_;
    std::optional<platform::Loudspeaker> loudspeaker_; ///< Opens with the first voice.
    bool deaf_ = false;
    std::uint8_t channel_ = net::kSquadChannel;
    VoiceReceiver receiver_;
};

} // namespace circuit::game
