#pragma once
#include "world/actor/system/System.hpp"

#include <cmath>
#include <numbers>

namespace perlin::server::actor {
    inline void
    flee(Self<ReadWrite<Panicking>, Read<Position>, ReadWrite<Pace>, Maybe<Goal, Patience>, Thinking> self,
         Change<Goal> goals, Change<Patience> patience, Change<Decided> decided, SharedWrite<Random> random) {
        const auto [panic, position, pace] = *self;
        --panic.ticks;
        if (!self.has<Goal>() || !self.has<Patience>()) {
            const double angle = random->between(0, 2 * std::numbers::pi);
            goals.put(self, {position.x + std::cos(angle) * 8, position.y, position.z + std::sin(angle) * 8});
            patience.put(self, {40});
        }
        pace.speed *= 1.6;
        decided.put(self);
    }

    inline void calmDown(Self<Read<Panicking>, Thinking> self, Change<Panicking> panics) {
        const auto [panic] = *self;
        if (panic.ticks <= 0) {
            panics.remove(self);
        }
    }
}
