#pragma once

#include <span>
#include <string_view>
#include <utility>

namespace circuit::game {

/// The keys of a flight and what they do, for the menus.
std::span<const std::pair<std::string_view, std::string_view>> key_list();

} // namespace circuit::game
