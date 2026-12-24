#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void dieOfWounds(Self<Read<Health>, Has<Creature>, Without<Dying>> self, Combat combat) {
        const auto [health] = *self;
        if (health.current <= 0) {
            combat.die(self, nullptr);
        }
    }

    // One that died in this tick does not move any more.
    inline void stopTheDead(Self<Read<Dying>> self, EndTurn endTurn) {
        endTurn();
    }
}
