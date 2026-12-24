#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    // A fish on land jumps about and dries out.
    inline void
    flop(Self<ReadWrite<Velocity>, Read<Age>, Has<Swims>, Without<InWater>, Maybe<OnGround>, Thinking> self,
         SharedWrite<Random> random, Combat combat) {
        const auto [velocity, age] = *self;
        if (self.has<OnGround>() && age.ticks % 10 == 0) {
            velocity.y = 0.3;
            velocity.x += (random->below(100) - 50) / 500.0;
            velocity.z += (random->below(100) - 50) / 500.0;
        }
        if (age.ticks % 20 == 0) {
            combat.hurt(self, 1.0f);
        }
    }
}
