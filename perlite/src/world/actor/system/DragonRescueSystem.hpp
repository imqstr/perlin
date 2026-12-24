#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    // Something pushed it out of the world: back above the island.
    inline void rescueDragon(Self<Read<Dragon>, ReadWrite<Position>, ReadWrite<Velocity>> self) {
        const auto [dragon, position, velocity] = *self;
        if (position.y < -40) {
            position = {0.5, 128, 0.5};
            velocity = {};
        }
    }

    inline void flapWings(Self<Read<Dragon>, Read<Position>, Read<Age>, Maybe<Sitting>> self,
                          Shared<Level> level, SharedWrite<Random> random, EndTurn endTurn) {
        const auto [dragon, position, age] = *self;
        endTurn();
        if (age.ticks % 20 != 0 || !random->oneIn(4) || self.has<Sitting>()) {
            return;
        }
        for (Session* player : level->players()) {
            const float pitch = 0.8f + static_cast<float>(random->below(30)) / 100.0f;
            player->PlaySoundTo("mob.enderdragon.flap", position.x, position.y, position.z, 5.0f, pitch);
        }
    }
}
