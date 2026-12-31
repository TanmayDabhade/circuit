#pragma once

#include "world/airport_layout.h"

namespace circuit::game {

/// The flat airfield every flight starts from, until generated terrain is drawn: of the size of the larger
/// airports in assets/world/airfields.txt, with a runway to the north.
inline world::Airfield starting_airfield() {
    world::Airfield airfield;
    airfield.length_m = 3000.0;
    airfield.stands = 16;
    return airfield;
}

} // namespace circuit::game
