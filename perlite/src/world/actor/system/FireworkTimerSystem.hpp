#pragma once
#include "world/actor/system/System.hpp"

#include <algorithm>

namespace perlin::server::actor {
    inline void burstOnTime(Self<Read<Firework>, Read<Age>, Read<Position>> self, Change<Landed> landed) {
        const auto [firework, age, position] = *self;
        if (age.ticks >= std::max(1, firework.lifetime)) {
            landed.put(self, {position.x, position.y, position.z});
        }
    }
}
