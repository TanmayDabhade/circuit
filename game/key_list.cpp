#include "game/key_list.h"

#include <array>

namespace circuit::game {
namespace {

constexpr std::array<std::pair<std::string_view, std::string_view>, 26> kKeys{{
    {"<Down>, <Up>", "Nose up, nose down"},
    {"<Left>, <Right>", "Roll"},
    {"<Z>, <X>", "Rudder and nose wheel"},
    {"<=> and <->", "Throttle up and down"},
    {"<]> and <[>", "Flaps down and up"},
    {"<G>", "Landing gear"},
    {"<B>", "Brakes"},
    {"<K>", "Speed brake out or in"},
    {"<J>", "Arresting hook down or up"},
    {"<O>", "Weapon bays open or shut"},
    {"<U>, <I>, <Space>", "Arm, cycle weapon, release"},
    {"<T>", "Call the tower"},
    {"<M>, <P>", "Map, and its next page"},
    {"<N>", "Range of the round map: 5 to 80 NM, off"},
    {"<1> to <0>", "Views; <9> is the cockpit"},
    {"Mouse, wheel", "Look around, closer or farther"},
    {"<W> <A> <S> <D> <Q> <E>, <R>", "Lean the head in the cockpit; <R> looks ahead"},
    {"<V>", "Visor of the helmet up or down"},
    {"Click", "Switches and gear handle in the cockpit"},
    {"<Enter>, <Y>", "With others: write to all, to the team"},
    {"<C>, <L>", "With others: hold to talk on the radio; its channel"},
    {"<Tab>", "With others: who is there, and their scores"},
    {"<F5> to <F8>", "With others: ready, taking off, on final, good flight"},
    {"<H>, <F>", "Instruments, fullscreen"},
    {"<Backspace>", "Start again"},
    {"Esc", "Pause and menu"},
}};

} // namespace

std::vector<std::pair<std::string, std::string>> key_list(const ControlBindings& controls) {
    std::vector<std::pair<std::string, std::string>> list;
    list.reserve(kKeys.size());
    for (const auto& [key, meaning] : kKeys) {
        list.emplace_back(controls.spelled(key), controls.spelled(meaning));
    }
    return list;
}

} // namespace circuit::game
