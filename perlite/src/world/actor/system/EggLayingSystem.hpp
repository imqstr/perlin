#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/mob/MobItems.hpp"

namespace perlin::server::actor {
    inline void layEggs(Self<ReadWrite<LaysEggs>, Read<Position>, Without<Baby>> self, Shared<Level> level,
                        SharedWrite<Random> random) {
        const auto [eggs, position] = *self;
        if (eggs.ticks < 0) {
            eggs.ticks = 6000 + random->below(6001);
        }
        if (--eggs.ticks <= 0) {
            level->dropItem(stackOf("minecraft:egg", 1), position.x, position.y + 0.5, position.z, 0, 0.15,
                            0);
            eggs.ticks = -1;
        }
    }
}
