#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/mob/MobItems.hpp"
#include "world/actor/projectile/Retrieval.hpp"

#include <cmath>

namespace perlin::server::actor {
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
