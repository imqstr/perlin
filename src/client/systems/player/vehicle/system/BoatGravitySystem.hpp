#pragma once
#include "client/systems/player/vehicle/component/Boat.hpp"
#include "client/systems/player/vehicle/component/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void pullBoatsDown(Query<ReadWrite<Velocity>, Has<Boat>> boats);
}
