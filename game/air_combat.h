#pragma once
#include "aircraft/stores.h"
#include "engine/input/input_state.h"
#include "simulation/aircraft_state.h"
#include "simulation/surface_query.h"
#include <string>

namespace circuit::game {
struct CombatInput {
    bool arm = false;
    bool cycle = false;
    bool fire = false;

    static CombatInput from_keys(const input::InputState& keys, bool clicked, bool armed) {
        const bool trigger = keys.pressed(input::Key::kSpace);
        return {clicked || keys.pressed(input::Key::kU) || (trigger && !armed), keys.pressed(input::Key::kI),
                trigger};
    }
};

// One scripted opponent and one shot in flight at a time. Positions stay in ECEF across render rebases.
class AirCombat {
public:
    void step(CombatInput input, const simulation::AircraftState& pilot, aircraft::Loadout& stores, bool open,
              const simulation::SurfaceQuery& ground);
    bool armed() const { return armed_; }
    bool target_visible() const { return visible_; }
    bool ground_target() const { return ground_target_; }
    /// A scripted training threat during the middle of each opposing pass.
    bool tracked() const { return visible_ && !ground_target_ && age_ >= 240 && age_ < 480; }
    bool locked() const { return lock_ >= 45; }
    bool flying() const { return elapsed_ > 0; }
    bool waiting() const { return pending_ > 0; }
    bool needs_bay(const aircraft::Loadout& stores) const;
    int flash() const { return flash_; }
    int hits() const { return hits_; }
    int misses() const { return misses_; }
    aircraft::Station station() const { return static_cast<aircraft::Station>(selected_); }
    std::string status(const aircraft::Loadout& stores, bool open) const;
    glm::dvec3 target{0};
    glm::dquat attitude{1, 0, 0, 0};
    glm::dvec3 missile{0};
    glm::dvec3 previous_missile{0};

private:
    bool armed_ = false, visible_ = false, lost_ = false, radar_ = false;
    bool ground_target_ = false;
    bool laser_ = false;
    int pending_ = 0;
    int flash_ = 0, lock_ = 0, elapsed_ = 0, duration_ = 0, hits_ = 0, misses_ = 0, delay_ = 0, age_ = 0;
    std::size_t selected_ = 0;
    double distance_ = 0;
    glm::dvec3 origin_{0}, launch_{0}, miss_point_{0};
    glm::dquat course_{1, 0, 0, 0};
    void select(const aircraft::Loadout& stores, bool next);
};
} // namespace circuit::game
