#include "engine/platform/head_tracker.h"

namespace circuit::platform {

struct HeadTracker::Impl {};

HeadTracker::HeadTracker() = default;
HeadTracker::~HeadTracker() = default;

void HeadTracker::listen(bool /*on*/) {}

HeadTracker::State HeadTracker::state() const {
    return State::kUnsupported;
}

std::optional<glm::dquat> HeadTracker::attitude() const {
    return std::nullopt;
}

} // namespace circuit::platform
