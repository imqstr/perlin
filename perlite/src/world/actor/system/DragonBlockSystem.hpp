#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    // Flies through most blocks and breaks them; those of the End and of players' strongholds slow it down.
    void breakBlocksWithDragon(
        Self<Read<Dragon>, Read<Position>, Read<Rotation>, ReadWrite<Velocity>, Without<Sitting>> self,
        Shared<Level> level);
}
