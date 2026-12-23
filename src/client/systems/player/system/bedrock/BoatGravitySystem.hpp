#pragma once
#include "client/systems/player/component/bedrock/Boat.hpp"
#include "client/systems/player/component/bedrock/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void pullBoatsDown(Query<ReadWrite<Velocity>, Has<Boat>> boats);
}
