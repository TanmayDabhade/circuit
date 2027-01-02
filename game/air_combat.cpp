#include "game/air_combat.h"
#include "simulation/simulation_clock.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace circuit::game {
namespace {
bool available(const aircraft::Loadout& stores, aircraft::Station station) {
    const auto* type = stores.at(station).type;
    return type && (type->role == aircraft::StoreRole::kAirToAir || type->guided_bomb()) &&
           stores.remaining(station) > 0;
}
bool internal(const aircraft::Loadout& stores, std::size_t index) {
    return stores.carriage().stations[index].mounting == aircraft::Mounting::kBay;
}
bool buried(const glm::dvec3& position, const simulation::SurfaceQuery& ground) {
    const auto point = simulation::geodetic_from_ecef(position);
    return point.height_m <= ground.sample(point).height_m;
}
} // namespace
bool AirCombat::needs_bay(const aircraft::Loadout& stores) const {
    return waiting() && internal(stores, selected_);
}
void AirCombat::select(const aircraft::Loadout& stores, bool next) {
    if (!next && available(stores, station()))
        return;
    lock_ = 0;
    for (std::size_t i = 0; i < stores.station_count(); ++i) {
        selected_ = (selected_ + 1) % stores.station_count();
        if (available(stores, station()))
            break;
    }
}
void AirCombat::step(CombatInput input, const simulation::AircraftState& pilot, aircraft::Loadout& stores,
                     bool open, const simulation::SurfaceQuery& ground) {
    if (input.cycle || input.arm || pilot.on_ground)
        pending_ = 0;
    if (flash_ > 0)
        --flash_;
    if (input.arm || pilot.on_ground) {
        armed_ = !pilot.on_ground && !armed_;
        if (!armed_) {
            if (flying())
                ++misses_;
            visible_ = false;
            flash_ = elapsed_ = lock_ = delay_ = 0;
            return;
        }
    }
    if (!armed_)
        return;
    if (delay_ > 0) {
        --delay_;
        return;
    }
    // A strike preset starts with its bombs. Keep selecting the same role after a pass.
    if (input.arm || (ground_target_ && !visible_ && !available(stores, station()))) {
        for (std::size_t i = 0; i < stores.station_count(); ++i) {
            const auto slot = static_cast<aircraft::Station>(i);
            const auto* type = stores.at(slot).type;
            if (type && type->guided_bomb() && stores.remaining(slot) > 0) {
                selected_ = i;
                break;
            }
        }
    }
    if (!flying()) {
        // Never launch a missile as a side effect of exhausting the bomb racks.
        if (ground_target_ && !available(stores, station()) && !input.cycle)
            return;
        select(stores, input.cycle);
        const auto* type = stores.at(station()).type;
        const bool bomb = type && type->guided_bomb();
        if (bomb != ground_target_) {
            ground_target_ = bomb;
            visible_ = false;
        }
        laser_ = bomb && type->guidance == aircraft::Guidance::kLaser;
    }
    if (!visible_) {
        if (!available(stores, station()))
            return;
        origin_ = pilot.position_ecef_m;
        course_ = pilot.ecef_from_body;
        age_ = 0;
        visible_ = true;
        if (ground_target_) {
            // A virtual range marker fixed on the surface ahead, independent of aircraft pitch and roll.
            const auto here = simulation::geodetic_from_ecef(origin_);
            const auto local = simulation::LocalFrame(here).ecef_from_local();
            auto heading = glm::inverse(local) * course_ * glm::dvec3(0, 0, -1);
            heading.y = 0;
            if (glm::length(heading) < .01)
                heading = {0, 0, -1};
            auto mark = simulation::geodetic_from_ecef(origin_ + local * (glm::normalize(heading) * 2200.));
            mark.height_m = ground.sample(mark).height_m + 1.;
            target = simulation::ecef_from_geodetic(mark);
            attitude = simulation::LocalFrame(mark).ecef_from_local();
        }
    }
    // Game encounter, not a model of a real seeker. Each opponent weaves across the player's initial heading.
    const double t = age_++ * simulation::kStepSeconds;
    if (!ground_target_) {
        const double turn = std::sin(t * .65);
        target = origin_ + course_ * glm::dvec3(130 * turn, 70 + 35 * std::sin(t * .35), -950 - 150 * t);
        attitude = course_ *
                   simulation::local_from_body(.51 * std::cos(t * .65), .08 * std::cos(t * .35), -.48 * turn);
    }
    const auto delta = target - pilot.position_ecef_m;
    distance_ = glm::length(delta);
    const double forward = glm::dot(delta, pilot.ecef_from_body * glm::dvec3(0, 0, -1));
    const bool clear = ground_target_ || !buried(target, ground);
    if (!clear || (!ground_target_ && (distance_ > 7000 || t > 35)) ||
        (ground_target_ && !flying() && (forward < 0 || t > 35))) {
        if (flying())
            ++misses_;
        visible_ = false;
        pending_ = elapsed_ = lock_ = 0;
        delay_ = 60;
        return;
    }
    if (flying()) {
        // Animate a launch arc. Losing a radar track commits the animation to a fly-by.
        if (!lost_ && ((radar_ && forward < .85 * distance_) || (laser_ && forward < 0))) {
            lost_ = true;
            launch_ = missile;
            duration_ = std::max(30, duration_ - elapsed_);
            elapsed_ = 1;
            miss_point_ = target + course_ * glm::dvec3(220, 100, -300);
        }
        previous_missile = missile;
        const double progress = static_cast<double>(elapsed_) / duration_;
        missile = glm::mix(launch_, lost_ ? miss_point_ : target, progress);
        if (ground_target_) {
            // Ease the game animation into a drop. No real ballistic or seeker model.
            const auto up = attitude * glm::dvec3(0, 1, 0);
            missile += up * glm::dot(launch_ - target, up) * progress * (1 - progress);
        } else
            missile += course_ * glm::dvec3(0, -12 * progress * (1 - progress), 0);
        const bool terrain = buried(missile, ground);
        if (terrain || elapsed_ >= duration_) {
            if (lost_ || terrain)
                ++misses_;
            else {
                ++hits_;
                flash_ = 32;
            }
            elapsed_ = 0;
            visible_ = false;
            delay_ = 120;
        } else
            ++elapsed_;
        return;
    }
    if (!available(stores, station()))
        return;
    const auto& fit = stores.at(station());
    radar_ = fit.type->guidance == aircraft::Guidance::kRadar;
    const bool tracking = ground_target_ ? forward > 0
                                         : distance_ > 150 && distance_ < (radar_ ? 4800 : 2100) &&
                                               forward > distance_ * (radar_ ? .92 : .96);
    lock_ = tracking ? std::min(lock_ + 1, 45) : 0;
    // A short tap survives acquisition and door travel, never another target or a lost track.
    if (!tracking)
        pending_ = 0;
    else if (input.fire)
        pending_ = 2 * simulation::kStepsPerSecond;
    else if (waiting())
        --pending_;
    if (!waiting() || !locked() || (internal(stores, selected_) && !open))
        return;
    pending_ = 0;
    if (!(ground_target_ ? stores.release_bomb(station()) : stores.release_missile(station())))
        return;
    launch_ = pilot.position_ecef_m + pilot.ecef_from_body * stores.carriage().stations[selected_].hook_m;
    previous_missile = missile = launch_;
    elapsed_ = 1;
    duration_ = ground_target_ ? 150 : static_cast<int>(std::clamp(distance_ * .14, 90., 320.));
    lost_ = false;
    lock_ = 0;
}
std::string AirCombat::status(const aircraft::Loadout& stores, bool open) const {
    if (!armed_)
        return "SAFE";
    const auto score = std::format("{} HIT  {} MISS", hits_, misses_);
    if (delay_ > 0)
        return (flash_ > 0 ? "TARGET HIT   " : "NEXT PASS   ") + score;
    if (!flying() && !available(stores, station()))
        return (ground_target_ ? "A/G EMPTY   I CYCLE   " : "NO TRAINING STORES   ") + score;
    const auto& type = *stores.at(station()).type;
    if (ground_target_) {
        const auto cue = flying()                     ? (lost_    ? "MARK LOST"
                                                         : laser_ ? "HOLD MARK"
                                                                  : "AWAY")
                         : needs_bay(stores) && !open ? "OPENING BAY"
                         : waiting()                  ? "DROP QUEUED"
                         : locked()                   ? "SPACE DROP"
                                                      : "MARKING";
        return std::format("A/G {} x{}   {}   {}", type.name, stores.count(type.name), cue, score);
    }
    const auto cue = flying()                               ? (lost_    ? "TRACK LOST"
                                                               : radar_ ? "HOLD TRACK"
                                                                        : "AWAY")
                     : needs_bay(stores) && !open           ? "OPENING BAY"
                     : waiting()                            ? "SHOT QUEUED"
                     : internal(stores, selected_) && !open ? "SPACE OPEN AND FIRE"
                     : locked()                             ? "LOCK  FIRE"
                     : lock_                                ? "ACQUIRING"
                                                            : "SEEK";
    return std::format("{} x{}   {}   {:.1f} KM   {}", type.name, stores.count(type.name), cue,
                       distance_ / 1000, score);
}
} // namespace circuit::game
