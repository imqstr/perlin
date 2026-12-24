#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/projectile/HitPoint.hpp"

#include <algorithm>

namespace perlin::server::actor {
    inline void
    stickInBlock(Self<Read<Impact>, ReadWrite<Position>, ReadWrite<Velocity>, Read<ImpactDamage>> self,
                 Change<Impact> impacts, Change<Stuck> stuck, Change<Critical> criticals,
                 Change<Pushed> pushed, Shared<Level> level, EndTurn endTurn) {
        constexpr double kDepth = 0.05;
        const auto [impact, position, velocity, power] = *self;
        endTurn();
        const auto hit = hitPoint(position, velocity, impact.t);
        impacts.remove(self);
        const double length = std::max(hit.length, 1e-6);
        position = {hit.x + velocity.x / length * kDepth, hit.y + velocity.y / length * kDepth,
                    hit.z + velocity.z / length * kDepth};
        velocity = {};
        stuck.put(self);
        criticals.remove(self);
        pushed.put(self);
        level->sound("BowHit", hit.x, hit.y, hit.z);
    }
}
