#pragma once

#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <optional>

namespace circuit::platform {

/// The motion sensors in the player's headphones: AirPods and the Beats that Apple's CoreMotion supports, on
/// macOS 14 and later. Everywhere else it is unsupported.
///
/// It has no thread of its own. The system delivers on the main queue while the window handles its events.
class HeadTracker {
public:
    enum class State {
        kUnsupported, ///< By this system or its version.
        kNotOffered,  ///< By this Mac, at the moment.
        kOff,
        /// macOS ends a program that asks for the sensors without an application around it, such as one
        /// started from a terminal. It has to be opened from the Finder.
        kNeedsFinder,
        kNotAllowed, ///< The player said no, or has not answered yet; see System Settings, Motion & Fitness.
        kNoHeadphones,
        kTracking,
    };

    HeadTracker();
    ~HeadTracker();
    HeadTracker(const HeadTracker&) = delete;
    HeadTracker& operator=(const HeadTracker&) = delete;

    /// Starts or stops listening. The first start makes macOS ask the player. Call once per frame: it also
    /// begins again after the answer.
    void listen(bool on);

    State state() const;

    /// How the head stands in a frame of +y up whose heading is arbitrary; the head has x right, y up and -z
    /// ahead. Nothing without a sample in the last two seconds; afterwards the heading may be another.
    std::optional<glm::dquat> attitude() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace circuit::platform
