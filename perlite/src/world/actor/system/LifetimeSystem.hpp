#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void growOlder(Self<ReadWrite<Age>> self) {
        const auto [age] = *self;
        ++age.ticks;
    }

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

    // An actor in a chunk that is not loaded waits there.
    inline void waitForChunk(Self<Read<Position>> self, Shared<Level> level, EndTurn endTurn) {
        const auto [position] = *self;
        if (!level->loaded(position.x, position.z)) {
            endTurn();
        }
    }
}
