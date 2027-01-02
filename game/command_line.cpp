#include "game/command_line.h"

#include "engine/core/file.h"
#include "game/flight_cameras.h"

#include <charconv>
#include <cstdlib>
#include <format>
#include <locale>
#include <sstream>

namespace circuit::game {
namespace {

std::optional<int> parse_positive(std::string_view text) {
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc() || end != text.data() + text.size() || value <= 0) {
        return std::nullopt;
    }
    return value;
}

std::optional<glm::uvec2> parse_size(std::string_view text) {
    constexpr int kLargest = 16384;
    const auto cross = text.find('x');
    if (cross == std::string_view::npos) {
        return std::nullopt;
    }
    const auto width = parse_positive(text.substr(0, cross));
    const auto height = parse_positive(text.substr(cross + 1));
    if (!width || !height || *width > kLargest || *height > kLargest) {
        return std::nullopt;
    }
    return glm::uvec2(*width, *height);
}

/// HH:MM on a 24-hour clock.
std::optional<std::chrono::minutes> parse_time(std::string_view text) {
    if (text.size() != 5 || text[2] != ':') {
        return std::nullopt;
    }
    for (const std::size_t digit : {0U, 1U, 3U, 4U}) {
        if (text[digit] < '0' || text[digit] > '9') {
            return std::nullopt;
        }
    }
    const int hours = (text[0] - '0') * 10 + text[1] - '0';
    const int minutes = (text[3] - '0') * 10 + text[4] - '0';
    if (hours > 23 || minutes > 59) {
        return std::nullopt;
    }
    return std::chrono::hours(hours) + std::chrono::minutes(minutes);
}

std::optional<simulation::AircraftControls> parse_controls(std::string_view text) {
    std::istringstream stream{std::string(text)};
    stream.imbue(std::locale::classic());
    simulation::AircraftControls controls;
    char comma1 = 0;
    char comma2 = 0;
    stream >> controls.pitch >> comma1 >> controls.roll >> comma2 >> controls.yaw;
    if (stream.fail() || !stream.eof() || comma1 != ',' || comma2 != ',') {
        return std::nullopt;
    }
    return controls;
}

} // namespace

std::optional<rendering::GraphicsQuality> quality_from_name(std::string_view name) {
    if (name == "low") {
        return rendering::GraphicsQuality::kLow;
    }
    if (name == "balanced") {
        return rendering::GraphicsQuality::kBalanced;
    }
    if (name == "high") {
        return rendering::GraphicsQuality::kHigh;
    }
    return std::nullopt;
}

core::Result<CommandLine> parse_command_line(std::span<const std::string_view> arguments) {
    CommandLine line;
    std::optional<std::string_view> loadout;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string_view option = arguments[i];
        if (option == "--help" || option == "-h") {
            line.show_help = true;
        } else if (option == "--version") {
            line.show_version = true;
        } else if (option == "--check-resources") {
            line.check_resources = true;
        } else if (option == "--host") {
            line.host = true;
        } else if (option == "--headless") {
            line.headless = true;
        } else if (option == "--frames" || option == "--size" || option == "--quality" ||
                   option == "--view" || option == "--screenshot" || option == "--controls" ||
                   option == "--record" || option == "--replay" || option == "--start" ||
                   option == "--time" || option == "--airport" || option == "--loadout" ||
                   option == "--aircraft" || option == "--join" || option == "--team" ||
                   option == "--public-address") {
            if (i + 1 == arguments.size()) {
                return core::Error{std::format("{} needs a value", option)};
            }
            const std::string_view value = arguments[++i];
            line.skip_menu =
                line.skip_menu || (option != "--size" && option != "--quality" && option != "--join" &&
                                   option != "--team" && option != "--public-address");
            bool valid = true;
            if (option == "--frames") {
                valid = (line.frames = parse_positive(value)).has_value();
            } else if (option == "--size") {
                valid = (line.size = parse_size(value)).has_value();
            } else if (option == "--quality") {
                valid = (line.quality = quality_from_name(value)).has_value();
            } else if (option == "--view") {
                valid = FlightCameras::has_view(value);
                line.view = value;
            } else if (option == "--controls") {
                valid = (line.held_controls = parse_controls(value)).has_value();
            } else if (option == "--start") {
                const auto start = start_from_name(value);
                valid = start.has_value();
                line.start = start.value_or(line.start);
            } else if (option == "--airport") {
                line.airport = value; // Only the world knows which there are.
            } else if (option == "--loadout") {
                loadout = value; // Which there are depends on the aircraft.
            } else if (option == "--aircraft") {
                line.aircraft = value;
            } else if (option == "--join") {
                line.join = value;
            } else if (option == "--public-address") {
                valid = (line.public_address = net::address_from_text(value)).has_value();
            } else if (option == "--team") {
                valid = value == "blue" || value == "red";
                line.team = value == "red" ? net::Team::kRed : net::Team::kBlue;
            } else if (option == "--time") {
                const auto time = parse_time(value);
                valid = time.has_value();
                line.local_time = time.value_or(line.local_time);
            } else if (option == "--record") {
                line.record = core::path_from_utf8(value);
            } else if (option == "--replay") {
                line.replay = core::path_from_utf8(value);
            } else {
                line.screenshot = core::path_from_utf8(value);
            }
            if (!valid) {
                return core::Error{std::format("'{}' is not a valid value for {}", value, option)};
            }
        } else if (option.starts_with("-psn_")) {
            // Older macOS versions pass a process serial number to applications opened from Finder.
        } else {
            return core::Error{std::format("Unknown option '{}'", option)};
        }
    }
    const aircraft::Carriage& carriage = aircraft::carriage_of(line.aircraft);
    line.loadout = aircraft::loadout_presets(carriage).front().loadout;
    if (loadout) {
        const auto chosen = aircraft::loadout_from_text(*loadout, carriage);
        if (!chosen) {
            return chosen.error();
        }
        line.loadout = chosen.value();
    }
    if (line.replay && (line.record || line.held_controls)) {
        return core::Error{"--replay cannot be combined with --record or --controls"};
    }
    if ((line.host || line.join) && (line.headless || (line.host && line.join))) {
        return core::Error{"Use either --host or --join, and with a window"};
    }
    if (line.headless && !line.frames) {
        line.frames = 10; // Without a window there is no other way to stop.
    }
    return line;
}

std::string_view command_line_help() {
    return R"(Usage: Circuit [options]

Without options, or with only --quality, --size and the options for playing with
others, Circuit begins with its launch screen.

  --quality low|balanced|high   Graphics preset (default: settings file)
  --size WIDTHxHEIGHT           Window size in points, or image size with --headless
  --view NAME                   quarter, left, right, front, rear, top, runway,
                                chase, cockpit or flyby
  --aircraft ID                 f16c (default), f22a, f18c, f35a or f15e
  --airport IDENT               Where to fly, such as BSTR (default BHAL). A wrong one lists all
  --start runway|stand|cold|air|carrier
                                Stand on the runway or on the apron, fly level towards the runway, or
                                stand on the catapult of the ship (F/A-18C only)
  --loadout NAME                What the aircraft carries. F-16C: dca (default), bags, dogfight, lgb,
                                jdam, sead, cas or clean. F-22A: air (default), jdam, sdb, patrol
                                or clean. F/A-18C: cap (default), lgb, jdam, ship, sead, cas,
                                sparrow or clean. F-35A: air (default), jdam, lgb, sdb, beast or
                                clean. F-15E: air (default), lgb, jdam, sdb, cas, iron, ferry
                                or clean. Or station by station, such as
                                1=AIM-120C,3=2xGBU-12,5R=SNIPER
  --time HH:MM                  Time of day at the airfield (default 15:10). The sun sets
                                at 18:00, and it is dark by 19:15
  --host                        Open a game that friends can join. The ONLINE page shows the invitation
  --join INVITATION             Join the game of a friend
  --public-address IP[:PORT]    Put this address into the invitation, if the router cannot open a port by
                                itself and you forwarded UDP port 47800 to this computer
  --team blue|red               Whose side to be on (default blue)
  --screenshot FILE.png         Save the final frame; use with --frames or --headless
  --frames N                    Exit after N frames
  --headless                    Render without opening a window
  --controls PITCH,ROLL,YAW     Hold these control positions, each -1 to 1
  --record FILE                 Save the flight controls of every simulation step
  --replay FILE                 Repeat a recorded flight; the keyboard then only moves the camera
  --check-resources             Verify the installed data files and exit
  --version, --help

Flight keys, by position on a US keyboard

  Down, Up                      Stick back, forward
  Left, Right                   Roll
  Z, X                          Left, right pedal
  = and -                       Throttle up, down while held
  ] and [                       Flaps down, up by one setting (automatic on the F-16C)
  G                             Gear handle up or down
  B                             Both wheel brakes while held
  , and .                       Left, right wheel brake while held
  T                             Call the tower
  M                             Map on and off; Shift+M turns its pages. Drag it, zoom with the
                                wheel, and click an airfield to choose it
  Enter, Y                      With other players: write to all, or to the own team
  Tab                           With other players: who is there, while held
  F5 to F8                      With other players: ready, taking off, on final, good flight
  Backspace                     Start again
  Esc                           Pause and open the menu

In the cockpit (9), drag to turn the head, W A S D Q E to lean, wheel to look closer, R to recentre,
and click to work switches or the gear handle.
)";
}

} // namespace circuit::game
