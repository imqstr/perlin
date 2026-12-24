#pragma once
#include "world/actor/combat/Blasts.hpp"
#include "world/actor/misc/SmallBodyMotion.hpp"
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void moveTnt(Self<ReadWrite<Position>, ReadWrite<Velocity>, Has<PrimedTnt>> self,
                        Change<OnGround> ground, Shared<Level> level) {
        const auto [position, velocity] = *self;
        velocity.y -= 0.04;
        const bool grounded = moveSmallBody(*level, position, velocity, 0.1);
        ground.set(self, grounded);
        velocity.x *= 0.98;
        velocity.y *= 0.98;
        velocity.z *= 0.98;
        if (grounded) {
            velocity.x *= 0.7;
            velocity.z *= 0.7;
        }
    }

    inline void burnTntFuse(Self<ReadWrite<Fuse>, Read<Position>, Read<ActorId>, Has<PrimedTnt>> self,
                            Shared<Level> level, Blasts blasts, Spawner spawner) {
        const auto [fuse, position, id] = *self;
        if (--fuse.ticks > 0) {
            return;
        }
        blasts.queue(position.x, position.y + 0.0625, position.z, 4.0f, id.value, level->rule("tntexplodes"));
        spawner.remove(self);
    }

    inline void setOffBlasts(Blasts blasts) {
        blasts.run();
    }
}
