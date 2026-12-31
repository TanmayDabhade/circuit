#include "engine/platform/head_tracker.h"

#include "engine/core/log.h"

#import <AvailabilityMacros.h>
#import <CoreMotion/CoreMotion.h>
#import <Foundation/Foundation.h>
#include <chrono>
#include <unistd.h>

// The headphone sensors came to the Mac with the SDK of macOS 14.
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 140000

namespace circuit::platform {
namespace {

using Clock = std::chrono::steady_clock;

/// Samples come some 25 times per second; without one for this long the headphones are off or elsewhere.
constexpr std::chrono::seconds kStale{2};

struct Sample {
    glm::dquat attitude{1.0, 0.0, 0.0, 0.0};
    std::optional<Clock::time_point> at;
};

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
};

HeadTracker::HeadTracker() : impl_(std::make_unique<Impl>()) {
    if (@available(macOS 14.0, *)) {
        CMHeadphoneMotionManager* manager = [[CMHeadphoneMotionManager alloc] init];
        if (manager.deviceMotionAvailable) {
            impl_->manager = manager;
        }
    }
}

HeadTracker::~HeadTracker() {
    listen(false);
}

void HeadTracker::listen(bool on) {
    if (@available(macOS 14.0, *)) {
        CMHeadphoneMotionManager* manager = impl_->manager;
        if (manager == nil) {
            return;
        }
        impl_->on = on;
        const CMAuthorizationStatus status = [CMHeadphoneMotionManager authorizationStatus];
        const bool authorized = status == CMAuthorizationStatusAuthorized;
        // Updates that began before the player's answer do not deliver after it.
        const bool answered = impl_->running && authorized && !impl_->was_authorized;
        if (impl_->running && (!on || answered)) {
            [manager stopDeviceMotionUpdates];
            impl_->running = false;
            impl_->sample->at.reset();
        }
        const bool can_start = authorized || (status == CMAuthorizationStatusNotDetermined && may_ask());
        if (on && !impl_->running && can_start) {
            impl_->running = true;
            impl_->was_authorized = authorized;
            const std::shared_ptr<Sample> sample = impl_->sample;
            [manager startDeviceMotionUpdatesToQueue:NSOperationQueue.mainQueue
                                         withHandler:^(CMDeviceMotion* motion, NSError* error) {
                                           if (motion == nil) {
                                               if (error != nil) {
                                                   core::log_warning("Headphone motion: {}",
                                                                     error.localizedDescription.UTF8String);
                                               }
                                               return;
                                           }
                                           // Apple's axes on the head are x right, y ahead, z up.
                                           const CMQuaternion q = motion.attitude.quaternion;
                                           sample->attitude = glm::dquat(q.w, q.x, q.z, -q.y);
                                           sample->at = Clock::now();
                                         }];
        }
    }
}

HeadTracker::State HeadTracker::state() const {
    if (@available(macOS 14.0, *)) {
        if (impl_->manager == nil) {
            return State::kUnsupported;
        }
        if (!impl_->on) {
            return State::kOff;
        }
        if (attitude()) {
            return State::kTracking;
        }
        const CMAuthorizationStatus status = [CMHeadphoneMotionManager authorizationStatus];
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
