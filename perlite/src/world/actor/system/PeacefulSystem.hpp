#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void leaveInPeaceful(Self<Has<Hostile>, Without<Persistent>> self, Shared<Level> level,
                                Combat combat, EndTurn endTurn) {
        if (level->difficulty() == 0) {
            combat.die(self, nullptr);
            endTurn();
        }
    }
}
