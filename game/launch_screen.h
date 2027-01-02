#pragma once

#include "engine/input/input_state.h"
#include "game/airfield_photo.h"
#include "game/chart.h"
#include "game/controls_page.h"
#include "game/flight_plan.h"
#include "game/logbook.h"
#include "game/online_view.h"
#include "game/settings.h"
#include "game/ui_panel.h"
#include "world/carrier.h"

#include <chrono>
#include <cstddef>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// "Afternoon, 15:00"
std::string name_of_time(std::chrono::minutes time);
/// "On the runway"
std::string_view words_for(StartPlace start);

/// The screen before a flight, over the whole window: where to fly from, with a map and a picture of the
/// airfield; the aircraft and what hangs under it; the pilot's record; the settings. It takes input, holds
/// the choices and describes itself as panels, without a window. The aircraft page leaves a hole in the
/// middle for the 3D model. Everything can be used by keyboard and by mouse.
class LaunchScreen {
public:
    enum class Action {
        kFly,        ///< Load the flight of plan().
        kFullscreen, ///< settings().fullscreen changed; so for the volume.
        kVolume,
        kQuit,
        kHost,     ///< Open a game for others; so for the next ones.
        kJoin,     ///< With invitation().
        kJoinHere, ///< The game nearby() of the network.
        kLeave,
        kCopyInvitation,
        kSay, ///< message().
    };
    enum class Page { kMission, kAircraft, kPilot, kSetup, kOnline, kControls };

    /// `world` and `logbook` must outlive it. `plan` is the first choice, with one of `aircraft`.
    LaunchScreen(const Settings& settings, FlightPlan plan, std::vector<AircraftChoice> aircraft,
                 const world::TerrainFunction& world, Logbook& logbook);

    /// Once per frame.
    std::optional<Action> update(const input::InputState& input, glm::uvec2 window_px);
    /// As of the last update(). Always as many, some of them empty.
    const std::vector<UiPanel>& panels() const { return panels_; }

    const FlightPlan& plan() const { return plan_; }
    const AircraftChoice& aircraft() const;
    /// Null for one that this game cannot draw, whatever somebody else says they fly.
    const AircraftChoice* flyable(std::string_view id) const;
    /// Whether this aircraft can fly with this load.
    bool ready() const { return !obstacle().has_value(); }
    const Settings& settings() const { return settings_; }
    /// They can change during a flight too.
    void set_settings(const Settings& settings) { settings_ = settings; }

    /// Offers to follow the player's head on the setup page. `status` says how the headphones are doing.
    void offer_head_tracking(std::string_view status) { head_status_ = status; }

    /// The microphones to choose from on the setup page, as the system names them.
    void offer_microphones(std::vector<std::string> names) { microphones_ = std::move(names); }

    /// What the online page shows. Time of day, and the airfield when a game or a side is joined, follow it.
    void set_online(OnlineView view);
    /// Whether typing writes into a line now.
    bool wants_text() const;
    net::Team team() const { return team_; }
    void set_team(net::Team team) { team_ = team; }
    const std::string& invitation() const { return invitation_; }
    void set_invitation(std::string_view code);
    std::size_t nearby() const { return nearby_; }
    /// What the player wrote, which empties the line.
    std::string take_message();

    Page page() const { return page_; }
    void show(Page page);
    /// The place of the 3D model's camera.
    struct Orbit {
        double yaw_rad = 0.75; ///< To the right of the nose, seen from the pilot.
        double pitch_rad = 0.17;
        double distance_m = 27.0;
    };
    const Orbit& orbit() const { return orbit_; }

private:
    enum class Item {
        kPage,
        kAirport,
        kStart,
        kTime,
        kAircraft,
        kPreset,
        kStation,
        kCallsign,
        kQuality,
        kVolume,
        kFullscreen,
        kVisor,
        kClouds,
        kHeadTracking,
        kMicrophone,
        kName,
        kTeam,
        kHost,
        kInvitation,
        kJoin,
        kJoinHere,
        kCopy,
        kLeave,
        kMessage,
        kQuit,
        kFly,
    };
    struct Choice {
        Item item = Item::kFly;
        std::size_t index = 0;
        bool operator==(const Choice&) const = default;
    };
    struct Control {
        Choice choice;
        glm::vec2 from{0.0F}; ///< Pixels of the window.
        glm::vec2 to{0.0F};
        float backwards_until = 0.0F; ///< A click left of it takes the previous one.
    };
    /// Lengths in pixels.
    struct Layout {
        glm::vec2 window{1.0F};
        float capital = 10.0F;
        float header = 0.0F;
        float footer = 0.0F; ///< Where they end and begin.
    };
    static Layout layout(glm::uvec2 window_px);

    void describe(const Layout& layout);
    void describe_header(const Layout& layout);
    void describe_footer(const Layout& layout);
    void describe_mission(const Layout& layout);
    void describe_aircraft(const Layout& layout);
    void describe_pilot(const Layout& layout);
    void describe_setup(const Layout& layout);
    void describe_online(const Layout& layout);
    void describe_controls(const Layout& layout);
    void describe_invitation(UiPanel& panel, float top);
    /// A line to write into. Returns where the next line begins.
    float text_line(UiPanel& panel, float top, Item item, std::string_view name, std::string_view text,
                    std::string_view hint = {});
    float button(UiPanel& panel, float top, Choice choice, std::string_view name, bool primary = false,
                 std::optional<Symbol> symbol = std::nullopt);
    /// Makes room on the screen for a panel between two points of the window.
    UiPanel& panel(glm::vec2 from, glm::vec2 to, bool glass = false);
    /// A line with a name and a value that has others before and after it. Returns where the next line
    /// begins.
    float choice_line(UiPanel& panel, float top, Choice choice, std::string_view name,
                      std::string_view value);
    /// The same for something that is on or off.
    float switch_line(UiPanel& panel, float top, Choice choice, std::string_view name, bool on);
    void add_control(const UiPanel& panel, Choice choice, glm::vec2 from, glm::vec2 to,
                     float backwards_until);
    bool focused(Choice choice) const { return focus_ == choice; }

    std::optional<Action> press(Choice choice);
    std::optional<Action> change(Choice choice, int direction);
    /// Back to the runway if the chosen aircraft does not fit the catapults.
    void leave_carrier_if_needed();
    void select_airport(std::size_t index);
    /// With the friends, or at least not among the others.
    void go_to_team();
    /// The line that has the focus, if it is one to write into.
    std::string* text();
    std::optional<Action> write(std::string& line, const input::InputState& input);
    /// Gives the focus back.
    void leave_line();
    std::size_t airport_index() const;
    void use_map(const input::InputState& input);
    ChartView chart_view() const;
    /// Why the flight cannot begin.
    std::optional<std::string> obstacle() const;
    std::string load_name() const;

    Settings settings_;
    FlightPlan plan_;
    std::vector<AircraftChoice> aircraft_;
    const world::TerrainFunction* world_;
    Logbook* logbook_;
    Page page_ = Page::kMission;
    Choice focus_;
    std::vector<UiPanel> panels_;
    std::size_t used_panels_ = 0;
    std::vector<Control> controls_;
    float capital_ = 10.0F;

    ReliefPicture relief_;
    AirfieldPhoto photo_;
    std::shared_ptr<const core::Image> chart_;
    bool chart_changed_ = true;
    glm::vec2 chart_from_{0.0F}; ///< Pixels of the window.
    glm::uvec2 chart_size_{0};
    world::CarrierTrack track_ = world::CarrierTrack::off_sterling();
    world::MapPositionKm chart_centre_km_{0.0};
    double chart_width_km_ = 420.0;

    OnlineView online_;
    net::Team team_ = net::Team::kBlue;
    std::string invitation_;
    std::string message_;
    std::size_t nearby_ = 0;

    Orbit orbit_;
    std::vector<std::string> microphones_;
    ControlsPage controls_page_{false};
    std::string head_status_; ///< Empty if this computer cannot follow a head.
    glm::vec2 pointer_px_{-1.0F};
    enum class Drag { kNone, kMap, kModel } drag_ = Drag::kNone;
    float dragged_px_ = 0.0F;
};

} // namespace circuit::game
