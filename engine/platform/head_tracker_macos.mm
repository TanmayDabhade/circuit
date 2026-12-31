#include "engine/platform/head_tracker.h"

#include "engine/core/log.h"

#import <AvailabilityMacros.h>
#import <CoreMotion/CoreMotion.h>
#import <Foundation/Foundation.h>
#include <algorithm>
#include <chrono>
#include <unistd.h>

// The headphone sensors came to the Mac with the SDK of macOS 14.
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 140000

namespace circuit::platform {
namespace {

using Clock = std::chrono::steady_clock;

/// Samples come some 25 times per second; without one for this long the headphones are off or elsewhere.
constexpr std::chrono::seconds kStale{2};

/// The first sample can take more than ten seconds. After this long without one the connection is stuck, and
/// only a new manager gets out of that.
constexpr std::chrono::seconds kStuck{30};

struct Sample {
    glm::dquat attitude{1.0, 0.0, 0.0, 0.0};
    double timestamp_s = 0.0; ///< The system's, to tell a new one.
    std::optional<Clock::time_point> at;

    void take(CMDeviceMotion* motion) {
        if (motion == nil || motion.timestamp == timestamp_s) {
            return;
        }
        // Apple's axes on the head are x right, y ahead, z up.
        const CMQuaternion q = motion.attitude.quaternion;
        attitude = glm::dquat(q.w, q.x, q.z, -q.y);
        timestamp_s = motion.timestamp;
        at = Clock::now();
    }
};

const char* name_of(HeadTracker::State state) {
    using enum HeadTracker::State;
    switch (state) {
    case kUnsupported:
        return "this system is too old";
    case kNotOffered:
        return "this Mac does not offer the sensors";
    case kOff:
        return "off";
    case kNeedsFinder:
        return "started from a terminal, so macOS would end the program; open it from the Finder";
    case kNotAllowed:
        return "not allowed, or macOS is still asking";
    case kNoHeadphones:
        return "allowed, but no headphones send motion to this Mac";
    case kTracking:
        return "tracking";
    }
    return "";
}

bool may_ask() {
    // Opened by the Finder or the Dock the parent is launchd, process 1. From a terminal macOS looks for the
    // reason for asking in the terminal's bundle, does not find it and ends the program.
    return getppid() == 1 &&
           [NSBundle.mainBundle objectForInfoDictionaryKey:@"NSMotionUsageDescription"] != nil;
}

} // namespace

struct HeadTracker::Impl {
    /// The block that receives samples shares it, as it may still run once after the end.
    std::shared_ptr<Sample> sample = std::make_shared<Sample>();
    id manager = nil; ///< CMHeadphoneMotionManager; the type does not exist before macOS 14.
    bool on = false;
    bool running = false;
    bool was_authorized = false;
    Clock::time_point began;
    State logged = State::kOff;

    void stop() API_AVAILABLE(macos(14.0)) {
        [static_cast<CMHeadphoneMotionManager*>(manager) stopDeviceMotionUpdates];
        manager = [[CMHeadphoneMotionManager alloc] init];
        running = false;
        sample->at.reset();
    }
    void start() API_AVAILABLE(macos(14.0)) {
        running = true;
        began = Clock::now();
        const std::shared_ptr<Sample> shared = sample;
        [static_cast<CMHeadphoneMotionManager*>(manager)
            startDeviceMotionUpdatesToQueue:NSOperationQueue.mainQueue
                                withHandler:^(CMDeviceMotion* motion, NSError* error) {
                                  shared->take(motion);
                                  if (error != nil) {
                                      core::log_warning("Headphone motion: {}",
                                                        error.localizedDescription.UTF8String);
                                  }
                                }];
    }
};

HeadTracker::HeadTracker() : impl_(std::make_unique<Impl>()) {
    if (@available(macOS 14.0, *)) {
        impl_->manager = [[CMHeadphoneMotionManager alloc] init];
    }
}

HeadTracker::~HeadTracker() {
    listen(false);
}

void HeadTracker::listen(bool on) {
    if (@available(macOS 14.0, *)) {
        Impl& impl = *impl_;
        impl.on = on;
        const CMAuthorizationStatus status = [CMHeadphoneMotionManager authorizationStatus];
        const bool authorized = status == CMAuthorizationStatusAuthorized;
        if (impl.running) {
            // The latest one, should the window not have let the main queue run.
            impl.sample->take(static_cast<CMHeadphoneMotionManager*>(impl.manager).deviceMotion);
            // Updates that began before the player's answer do not deliver after it.
            const bool answered = authorized && !impl.was_authorized;
            const Clock::time_point heard = std::max(impl.began, impl.sample->at.value_or(impl.began));
            const bool stuck = authorized && Clock::now() - heard > kStuck;
            if (!on || answered || stuck) {
                impl.stop();
            }
        }
        const bool can_start = authorized || (status == CMAuthorizationStatusNotDetermined && may_ask());
        if (on && !impl.running && can_start &&
            static_cast<CMHeadphoneMotionManager*>(impl.manager).deviceMotionAvailable) {
            impl.was_authorized = authorized;
            impl.start();
        }
        if (const State now = state(); now != impl.logged) {
            impl.logged = now;
            core::log_info("Head tracking: {}", name_of(now));
        }
    }
}

HeadTracker::State HeadTracker::state() const {
    if (@available(macOS 14.0, *)) {
        if (!impl_->on) {
            return State::kOff;
        }
        if (attitude()) {
            return State::kTracking;
        }
        const CMAuthorizationStatus status = [CMHeadphoneMotionManager authorizationStatus];
        if (!static_cast<CMHeadphoneMotionManager*>(impl_->manager).deviceMotionAvailable) {
            return State::kNotOffered;
        }
        if (status == CMAuthorizationStatusAuthorized) {
            return State::kNoHeadphones;
        }
        if (status == CMAuthorizationStatusNotDetermined && !may_ask()) {
            return State::kNeedsFinder;
        }
        return State::kNotAllowed;
    }
    return State::kUnsupported;
}

std::optional<glm::dquat> HeadTracker::attitude() const {
    const Sample& sample = *impl_->sample;
    if (!sample.at || Clock::now() - *sample.at > kStale) {
        return std::nullopt;
    }
    return sample.attitude;
}

} // namespace circuit::platform

#else
#include "engine/platform/head_tracker_none.cpp"
#endif
