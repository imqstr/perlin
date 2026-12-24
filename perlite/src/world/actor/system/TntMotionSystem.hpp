#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/misc/SmallBodyMotion.hpp"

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
}
