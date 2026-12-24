#pragma once
#include "world/actor/system/System.hpp"

#include <cmath>

namespace perlin::server::actor {
    // Without its own decisions a mob still falls, swims, burns and gets pushed.
    inline void standStill(Self<Has<NoAi>> self, Change<Goal> goals, Change<Target> targets,
                           Change<Fuse> fuses) {
        goals.remove(self);
        targets.remove(self);
        fuses.remove(self);
    }

    // A plugin leads the mob somewhere; until it is there, the mob has no wishes of its own.
    inline void followOrder(Self<Read<MoveOrder>, ReadWrite<Pace>, Without<NoAi>> self, Change<Goal> goals,
                            Change<Target> targets, Change<Fuse> fuses) {
        const auto [order, pace] = *self;
        targets.remove(self);
        fuses.remove(self);
        goals.put(self, {order.x, order.y, order.z});
        pace.speed *= order.speed;
    }

    inline void finishOrder(Self<ReadWrite<MoveOrder>, Read<Position>, Without<NoAi>, Maybe<Goal>> self,
                            Change<MoveOrder> orders, Change<Goal> goals, Change<GroundPath> paths) {
        const auto [order, position] = *self;
        const bool arrived = !self.has<Goal>() &&
                             std::hypot(position.x - order.x, position.z - order.z) < 0.5 &&
                             std::abs(position.y - order.y) < 1.0;
        if (--order.ticks <= 0 || arrived) {
            orders.remove(self);
            goals.remove(self);
            paths.remove(self);
        }
    }
}
