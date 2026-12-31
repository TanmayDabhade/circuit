#include "game/visor.h"

#include <catch_amalgamated.hpp>

using namespace circuit;

TEST_CASE("The visor clears the canopy, and darkens only if it is tinted", "[visor]") {
    game::Visor visor;
    visor.update(false, true, 1.0);
    CHECK(visor.hides_canopy());
    CHECK(visor.transmission() == 1.0);
    visor.update(true, true, 1.0);
    CHECK(visor.hides_canopy());
    CHECK(visor.transmission() < 0.6);
    CHECK(visor.transmission() > 0.12); // No darker than a real one.
    visor.toggle();
    visor.update(true, true, 1.0);
    CHECK_FALSE(visor.hides_canopy());
    CHECK(visor.transmission() == 1.0);
}

TEST_CASE("A tinted visor comes down gradually and only before the pilot's eyes", "[visor]") {
    game::Visor visor;
    visor.toggle();
    visor.update(true, true, 1.0);
    visor.toggle();
    visor.update(true, true, 0.05);
    const double moving = visor.transmission();
    CHECK(moving < 1.0);
    visor.update(true, true, 0.05);
    CHECK(visor.transmission() < moving);
    visor.update(true, false, 0.016);
    CHECK(visor.transmission() == 1.0);
    CHECK_FALSE(visor.hides_canopy());
}
