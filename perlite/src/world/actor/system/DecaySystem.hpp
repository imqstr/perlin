#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    // The rest of the list is for mobs.
    inline void finishThings(Self<Read<Age>, Without<Creature>> self, EndTurn endTurn) {
        endTurn();
    }

    // The dead stay for a second, so that clients can show them fall over.
    inline void decay(Self<ReadWrite<Dying>> self, Spawner spawner, EndTurn endTurn) {
        const auto [dying] = *self;
        if (++dying.ticks > 20) {
            spawner.remove(self);
        } else {
            endTurn();
        }
    }
}
