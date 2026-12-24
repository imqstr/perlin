#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void coolDownBreeding(Self<ReadWrite<BreedCooldown>> self, Change<BreedCooldown> cooldowns) {
        const auto [cooldown] = *self;
        if (--cooldown.ticks <= 0) {
            cooldowns.remove(self);
        }
    }

    inline void fallOutOfLove(Self<ReadWrite<InLove>> self, Change<InLove> love, Change<Courting> courting) {
        const auto [inLove] = *self;
        if (--inLove.ticks <= 0) {
            love.remove(self);
            courting.remove(self);
        }
    }
}
