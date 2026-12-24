#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/combat/Blasts.hpp"

namespace perlin::server::actor {
    inline void burnTntFuse(Self<ReadWrite<Fuse>, Read<Position>, Read<ActorId>, Has<PrimedTnt>> self,
                            Shared<Level> level, Blasts blasts, Spawner spawner) {
        const auto [fuse, position, id] = *self;
        if (--fuse.ticks > 0) {
            return;
        }
        blasts.queue(position.x, position.y + 0.0625, position.z, 4.0f, id.value, level->rule("tntexplodes"));
        spawner.remove(self);
    }
}
