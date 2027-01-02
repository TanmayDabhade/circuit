#pragma once

#include "game/control_map.h"

#include <string>
#include <utility>
#include <vector>

namespace circuit::game {

/// The keys of a flight and what they do, as the player has chosen them.
std::vector<std::pair<std::string, std::string>> key_list(const ControlBindings& controls);

} // namespace circuit::game
