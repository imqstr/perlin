#pragma once
#include "world/actor/system/System.hpp"

#include <algorithm>
#include <limits>

namespace perlin::server::actor {
    inline void despawnFarFromPlayers(Self<Read<Position>, Has<Creature>, Without<Persistent>> self,
                                      Shared<Level> level, SharedWrite<Random> random, Spawner spawner) {
        const auto [position] = *self;
        double nearest = std::numeric_limits<double>::max();
        for (const Session* player : level->players()) {
            const double dx = player->X() - position.x, dy = player->Y() - position.y,
                         dz = player->Z() - position.z;
            nearest = std::min(nearest, dx * dx + dy * dy + dz * dz);
        }
        if (nearest > 128.0 * 128.0 || (nearest > 32.0 * 32.0 && random->oneIn(800))) {
            spawner.remove(self);
        }
    }

    inline void leaveInPeaceful(Self<Has<Hostile>, Without<Persistent>> self, Shared<Level> level,
                                Combat combat, EndTurn endTurn) {
        if (level->difficulty() == 0) {
            combat.die(self, nullptr);
            endTurn();
        }
    }
}
