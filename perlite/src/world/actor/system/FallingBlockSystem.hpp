#pragma once
#include "world/actor/system/System.hpp"

#include <cmath>

namespace perlin::server::actor {
    inline void
    dropFallingBlocks(Self<Read<FallingBlock>, Read<Age>, ReadWrite<Position>, ReadWrite<Velocity>> self,
                      Shared<Level> level, Spawner spawner) {
        const auto [falling, age, position, velocity] = *self;
        if (age.ticks > 600 || position.y < kMinY - 64) {
            spawner.remove(self);
            return;
        }
        velocity.y = (velocity.y - 0.04) * 0.98;
        const double landing = position.y + velocity.y;
        const auto from = blockAt(position);
        const int lowest = static_cast<int>(std::floor(landing));
        for (int y = from.y - (position.y == from.y ? 1 : 0); y >= lowest; --y) {
            if (y >= kMinY && FallingFree(level->block(from.x, y, from.z))) {
                continue;
            }
            if (y >= kMinY && FallingFree(level->block(from.x, y + 1, from.z))) {
                level->setBlock(from.x, y + 1, from.z, falling.block);
            }
            spawner.remove(self);
            return;
        }
        position.y = landing;
    }
}
