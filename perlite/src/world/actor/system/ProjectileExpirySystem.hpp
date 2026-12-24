#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/projectile/Retrieval.hpp"

namespace perlin::server::actor {
    inline void expireProjectiles(Self<Read<Projectile>, Read<Age>, Without<Landed>> self,
                                  Retrieval retrieval) {
        const auto [projectile, age] = *self;
        if (age.ticks > 1200) {
            retrieval.expire(self);
        }
    }
}
