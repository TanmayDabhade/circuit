#include "game/text_entry.h"

namespace circuit::game {

void type_into(std::string& line, std::string_view typed, std::size_t most) {
    for (const char each : typed) {
        if (each == '\b') {
            if (!line.empty()) {
                line.pop_back();
            }
        } else if (each >= ' ' && each <= '~' && line.size() < most) {
            line.push_back(each);
        }
    }
}

} // namespace circuit::game
