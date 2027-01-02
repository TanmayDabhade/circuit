#include "engine/input/button.h"

#include <algorithm>
#include <array>
#include <format>
#include <limits>
#include <span>

namespace circuit::input {
namespace {

struct Name {
    std::uint16_t code;
    std::string_view text;
};

constexpr std::array<Name, 79> kKeys{{
    {40, "Enter"},       {41, "Esc"},         {42, "Backspace"},
    {43, "Tab"},         {44, "Space"},       {45, "-"},
    {46, "="},           {47, "["},           {48, "]"},
    {49, "\\"},          {51, ";"},           {52, "'"},
    {53, "`"},           {54, ","},           {55, "."},
    {56, "/"},           {57, "Caps lock"},   {58, "F1"},
    {59, "F2"},          {60, "F3"},          {61, "F4"},
    {62, "F5"},          {63, "F6"},          {64, "F7"},
    {65, "F8"},          {66, "F9"},          {67, "F10"},
    {68, "F11"},         {69, "F12"},         {70, "Print"},
    {71, "Scroll lock"}, {72, "Pause"},       {73, "Insert"},
    {74, "Home"},        {75, "Page up"},     {76, "Delete"},
    {77, "End"},         {78, "Page down"},   {79, "Right"},
    {80, "Left"},        {81, "Down"},        {82, "Up"},
    {83, "Num lock"},    {84, "Num /"},       {85, "Num *"},
    {86, "Num -"},       {87, "Num +"},       {88, "Num Enter"},
    {89, "Num 1"},       {90, "Num 2"},       {91, "Num 3"},
    {92, "Num 4"},       {93, "Num 5"},       {94, "Num 6"},
    {95, "Num 7"},       {96, "Num 8"},       {97, "Num 9"},
    {98, "Num 0"},       {99, "Num ."},       {103, "Num ="},
    {104, "F13"},        {105, "F14"},        {106, "F15"},
    {107, "F16"},        {108, "F17"},        {109, "F18"},
    {110, "F19"},        {111, "F20"},        {112, "F21"},
    {113, "F22"},        {114, "F23"},        {115, "F24"},
    {224, "Left Ctrl"},  {225, "Left Shift"}, {226, "Left Alt"},
    {227, "Left Cmd"},   {228, "Right Ctrl"}, {229, "Right Shift"},
    {230, "Right Alt"},
}};

constexpr std::array<Name, 21> kGamepad{{
    {0, "A"},
    {1, "B"},
    {2, "X"},
    {3, "Y"},
    {4, "Back"},
    {5, "Guide"},
    {6, "Start"},
    {7, "Left stick"},
    {8, "Right stick"},
    {9, "LB"},
    {10, "RB"},
    {11, "D-pad up"},
    {12, "D-pad down"},
    {13, "D-pad left"},
    {14, "D-pad right"},
    {15, "Share"},
    {16, "Right paddle 1"},
    {17, "Left paddle 1"},
    {18, "Right paddle 2"},
    {19, "Left paddle 2"},
    {20, "Touchpad"},
}};

constexpr std::array<std::string_view, 4> kDirections{"up", "right", "down", "left"};
constexpr std::uint16_t kFirstLetter = 4;
constexpr std::uint16_t kFirstDigit = 30; ///< The 1. The 0 comes after the 9.

std::span<const Name> names(Button::Device device) {
    return device == Button::Device::kKeyboard  ? std::span<const Name>(kKeys)
           : device == Button::Device::kGamepad ? std::span<const Name>(kGamepad)
                                                : std::span<const Name>();
}

/// What comes before the number of a button without a name of its own.
std::string_view numbered(Button::Device device) {
    return device == Button::Device::kKeyboard ? "Key "
           : device == Button::Device::kMouse  ? "Mouse "
                                               : "Button ";
}

std::optional<std::uint16_t> number(std::string_view text) {
    constexpr std::string_view kDigits = "0123456789";
    unsigned value = 0;
    for (const char digit : text) {
        const std::size_t at = kDigits.find(digit);
        value = 10 * value + static_cast<unsigned>(at);
        if (at == std::string_view::npos || value > std::numeric_limits<std::uint16_t>::max()) {
            return std::nullopt;
        }
    }
    return text.empty() ? std::nullopt : std::optional(static_cast<std::uint16_t>(value));
}

} // namespace

std::string name_of(Button button) {
    const int code = button.code;
    if (button.device == Button::Device::kKeyboard) {
        if (code >= kFirstLetter && code < kFirstLetter + 26) {
            return std::string(1, static_cast<char>('A' + code - kFirstLetter));
        }
        if (code >= kFirstDigit && code < kFirstDigit + 10) {
            return std::to_string((code - kFirstDigit + 1) % 10);
        }
    }
    const auto known = names(button.device);
    if (const auto found = std::ranges::find(known, button.code, &Name::code); found != known.end()) {
        return std::string(found->text);
    }
    if (button.device == Button::Device::kJoystick && code >= kFirstHat) {
        const int hat = (code - kFirstHat) / 4;
        const std::string_view direction = kDirections.at(static_cast<std::size_t>((code - kFirstHat) % 4));
        return hat == 0 ? std::format("Hat {}", direction) : std::format("Hat {} {}", hat + 1, direction);
    }
    // Joysticks carry their numbers from 1.
    return std::format("{}{}", numbered(button.device),
                       button.device == Button::Device::kJoystick ? code + 1 : code);
}

std::optional<Button> button_from_name(Button::Device device, std::string_view name) {
    const auto known = names(device);
    if (const auto found = std::ranges::find(known, name, &Name::text); found != known.end()) {
        return Button{device, found->code};
    }
    if (device == Button::Device::kKeyboard && name.size() == 1) {
        const int letter = static_cast<unsigned char>(name.front());
        if (letter >= 'A' && letter <= 'Z') {
            return Button{device, static_cast<std::uint16_t>(letter - 'A' + kFirstLetter)};
        }
        if (letter >= '0' && letter <= '9') {
            return Button{device, static_cast<std::uint16_t>((letter - '0' + 9) % 10 + kFirstDigit)};
        }
    }
    if (device == Button::Device::kJoystick) {
        for (int hat = 0; hat < 4; ++hat) {
            for (int direction = 0; direction < 4; ++direction) {
                const Button button = hat_button(hat, static_cast<HatDirection>(direction));
                if (name_of(button) == name) {
                    return button;
                }
            }
        }
    }
    if (!name.starts_with(numbered(device))) {
        return std::nullopt;
    }
    const auto value = number(name.substr(numbered(device).size()));
    if (!value || *value >= kFirstHat || (device == Button::Device::kJoystick && *value == 0)) {
        return std::nullopt;
    }
    return Button{device,
                  static_cast<std::uint16_t>(device == Button::Device::kJoystick ? *value - 1 : *value)};
}

} // namespace circuit::input
