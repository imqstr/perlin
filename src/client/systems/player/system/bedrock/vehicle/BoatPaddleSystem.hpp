#pragma once
#include "client/systems/player/component/bedrock/vehicle/RiderInput.hpp"
#include "client/systems/player/component/bedrock/vehicle/BoatPaddles.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void rowBoats(Query<ReadWrite<BoatPaddles>, Read<RiderInput>> boats);
}
