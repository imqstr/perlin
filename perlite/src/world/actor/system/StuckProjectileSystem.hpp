#pragma once
#include "world/actor/mob/MobItems.hpp"
#include "world/actor/projectile/HitPoint.hpp"
#include "world/actor/projectile/Retrieval.hpp"
#include "world/actor/system/System.hpp"

#include <algorithm>
#include <cmath>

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

    // An arrow in a block waits to be picked up, and falls again when the block goes.
    inline void restInBlock(Self<ReadWrite<Stuck>, ReadWrite<Velocity>, Read<Position>, Read<Shooter>,
                                 Read<ActorId>, Maybe<Trident, Recoverable>>
                                self,
                            Reach<Potion, Recoverable> tips, Change<Stuck> stuck, Shared<Level> level,
                            SharedWrite<Outbox> outbox, Retrieval retrieval, Spawner spawner,
                            EndTurn endTurn) {
        constexpr int kWearTicks = 600, kGoneTicks = 1200;
        const auto [resting, velocity, position, shooter, id] = *self;
        if (!level->solidBlock(position.x, position.y, position.z)) {
            stuck.remove(self);
            velocity = {};
            return;
        }
        endTurn();
        if (++resting.ticks > kGoneTicks) {
            retrieval.expire(self);
            return;
        }
        if (auto* tip = tips.find<Potion>(self); tip && tip->meta && resting.ticks >= kWearTicks) {
            tip->meta = 0;
            if (auto* kept = tips.find<Recoverable>(self)) {
                kept->stack = stackOf("minecraft:arrow", 1);
            }
        }
        for (Session* player : level->players()) {
            if (player->Spectator() || player->Dead() ||
                (self.has<Trident>() && player->Id() != shooter.id)) {
                continue;
            }
            const double dx = player->X() - position.x, dy = (player->Y() - 0.9) - position.y,
                         dz = player->Z() - position.z;
            if (std::abs(dx) > 1.0 || std::abs(dz) > 1.0 || std::abs(dy) > 1.5) {
                continue;
            }
            if (self.has<Recoverable>()) {
                if (retrieval.collect(self, *player)) {
                    return;
                }
            } else if (player->Creative()) {
                outbox->taken.push_back({id.value, player->Id()});
                spawner.remove(self);
                return;
            }
        }
    }
}
