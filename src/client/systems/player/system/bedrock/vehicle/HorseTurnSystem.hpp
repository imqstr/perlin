#pragma once
#include "client/systems/player/component/bedrock/vehicle/RiderInput.hpp"
#include "client/systems/player/component/bedrock/vehicle/Horse.hpp"
#include "client/systems/player/component/bedrock/vehicle/Rotation.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void turnHorses(Query<ReadWrite<Rotation>, Read<RiderInput>, Has<Horse>> horses);
}
