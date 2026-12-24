#pragma once
#include "client/systems/player/component/bedrock/vehicle/Boat.hpp"
#include "client/systems/player/component/bedrock/vehicle/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void pullBoatsDown(Query<ReadWrite<Velocity>, Has<Boat>> boats);
}
