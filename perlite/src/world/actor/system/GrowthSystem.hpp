#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void coolDownGrowthItem(Self<ReadWrite<GrowthItemCooldown>> self,
                                   Change<GrowthItemCooldown> cooldowns) {
        const auto [cooldown] = *self;
        if (--cooldown.ticks <= 0) {
            cooldowns.remove(self);
        }
    }

    inline void growUp(Self<ReadWrite<Baby>, Read<Grows>, Read<ActorId>, Maybe<Breeds, GrowthPaused>> self,
                       Change<Baby> babies, SharedWrite<Outbox> outbox) {
        constexpr int kGrownUp = 76;
        const auto [baby, grows, id] = *self;
        if (baby.growTicks < 0) {
            baby.growTicks = grows.ticks;
        }
        if (self.has<GrowthPaused>() || (baby.growTicks > 0 && --baby.growTicks > 0)) {
            return;
        }
        babies.remove(self);
        if (self.has<Breeds>()) {
            outbox->events.push_back({id.value, kGrownUp});
        }
    }
}
