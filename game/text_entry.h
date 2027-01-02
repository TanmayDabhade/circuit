#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace circuit::game {

/// Adds what was typed to `line`, which stays printable ASCII of at most `most` characters. A backspace
/// character takes one away.
void type_into(std::string& line, std::string_view typed, std::size_t most);

} // namespace circuit::game
