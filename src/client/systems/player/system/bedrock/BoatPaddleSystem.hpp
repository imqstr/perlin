#pragma once
#include "client/systems/player/component/bedrock/RiderInput.hpp"
#include "client/systems/player/component/bedrock/BoatPaddles.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void rowBoats(Query<ReadWrite<BoatPaddles>, Read<RiderInput>> boats);
}
