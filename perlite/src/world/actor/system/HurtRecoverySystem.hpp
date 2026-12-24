#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void recoverFromHurt(Self<ReadWrite<Invulnerable>, Maybe<Dragon>> self,
                                Change<Invulnerable> shields) {
        const auto [shield] = *self;
        shield.ticks -= self.has<Dragon>() ? 2 : 1;
        if (shield.ticks <= 0) {
            shields.remove(self);
        }
    }

    inline void forgetAttacker(Self<ReadWrite<LastAttacker>> self, Change<LastAttacker> attackers) {
        const auto [attacker] = *self;
        if (--attacker.ticks <= 0) {
            attackers.remove(self);
        }
    }
}
