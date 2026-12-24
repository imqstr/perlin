#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void startThinking(Self<ReadWrite<Pace>, Read<Definition>, Maybe<Baby>> self,
                              Change<Decided> decided) {
        const auto [pace, definition] = *self;
        pace.speed = definition.def->speed * (self.has<Baby>() ? 1.5 : 1.0);
        decided.remove(self);
    }

    inline void
    slowToStroll(Self<ReadWrite<Pace>, Read<Strolls>, Without<Target>, Maybe<Panicking>, Thinking> self) {
        const auto [pace, strolls] = *self;
        if (const auto* panic = self.find<Panicking>(); !panic || panic->ticks <= 0) {
            pace.speed *= strolls.speed;
        }
    }
}
