#pragma once

#include "game/text_canvas.h"

#include <cstdint>

namespace circuit::game {

/// Small pictures beside words, drawn for Circuit as lines and shapes, sharp at every size.
enum class Symbol : std::uint8_t {
    kMap,
    kAircraft,
    kPilot,
    kSetup,
    kFriends,
    kTakeOff,
    kReady,
    kWarning,
    kCopy,
    kLeave,
    kBack,
    kOnward,
};

/// In a square with sides of `size_px` around `middle_px`.
void draw(TextCanvas& canvas, Symbol symbol, glm::vec2 middle_px, float size_px, const TextColor& color);

} // namespace circuit::game
