#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    // The next point on the way is the goal itself, until a wall makes a mob on foot look for a path.
    inline void headForGoal(Self<ReadWrite<Goal>, Has<Creature>, Maybe<Target>> self, Shared<Level> level) {
        const auto [goal] = *self;
        const auto* target = self.find<Target>();
        const Session* player = target ? level->player(target->player) : nullptr;
        goal.nextX = goal.x;
        goal.nextY = player ? player->Y() - kEyeHeight : goal.y;
        goal.nextZ = goal.z;
    }

    void findPath(Self<ReadWrite<Goal>, Read<Position>, Read<Age>, Has<Creature>,
                       Without<Flies, Swims, InWater>, Maybe<OnGround, PathDelay>, Shape>
                      self,
                  Reach<GroundPath> paths, Change<GroundPath> path, Change<PathDelay> delays,
                  Shared<Level> level, SharedWrite<Budget> budget);

    inline void forgetPath(Self<Read<GroundPath>, Without<Goal>> self, Change<GroundPath> paths) {
        paths.remove(self);
    }
}
