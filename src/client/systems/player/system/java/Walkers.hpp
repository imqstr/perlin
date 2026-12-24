#pragma once
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/java/BoatPassenger.hpp"
#include "client/systems/player/component/shared/Immobile.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    // Players who move by themselves, on foot, in a fluid or through the air.
    template <class... Terms>
    using JavaWalkers = Query<Terms..., Without<BoatPassenger, Immobile, Passenger>>;
}
