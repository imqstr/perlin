#pragma once
#include "client/systems/player/component/RiderInput.hpp"
#include "client/systems/player/vehicle/component/BoatPaddles.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void rowBoats(Query<ReadWrite<BoatPaddles>, Read<RiderInput>> boats);
}
