#pragma once
#include "network/session/GameplayRules.hpp"
#include "world/actor/system/System.hpp"

#include <cmath>

namespace perlin::server::actor {
    // An item in a chunk that is not loaded neither falls nor ages.
    inline void ageItems(Self<ReadWrite<Age>, Read<Position>, Read<DroppedItem>> self, Shared<Level> level,
                         EndTurn endTurn) {
        const auto [age, position, item] = *self;
        if (level->loaded(position.x, position.z)) {
            ++age.ticks;
        } else {
            endTurn();
        }
    }

    inline void moveItems(Self<ReadWrite<Position>, ReadWrite<Velocity>, Read<DroppedItem>> self,
                          Change<OnGround> ground, Change<Resting> resting, Shared<Level> level) {
        const auto [position, velocity, item] = *self;
        const int bottom = RangeOf(level->dimension).minY;
        const auto solid = [&](double x, double y, double z) {
            return blockAt(x, y, z).y >= bottom && (!level->loaded(x, z) || level->solidBlock(x, y, z));
        };
        const Position from = position;
        velocity.y -= 0.04;
        double y = position.y + velocity.y;
        bool landed = false;
        if (velocity.y < 0) {
            if (const auto landing = gameplay::ItemLanding(position.y, y, [&](int block) {
                    return solid(position.x, block, position.z);
                })) {
                y = *landing;
                velocity.y = 0;
                landed = true;
            }
        }
        position.y = y;
        const double x = position.x + velocity.x, z = position.z + velocity.z;
        if (!solid(x, position.y + 0.1, position.z)) {
            position.x = x;
        } else {
            velocity.x = 0;
        }
        if (!solid(position.x, position.y + 0.1, z)) {
            position.z = z;
        } else {
            velocity.z = 0;
        }
        const double friction = landed ? 0.6 * 0.98 : 0.98;
        velocity = {velocity.x * friction, velocity.y * 0.98, velocity.z * friction};
        ground.set(self, landed);
        const double moved =
            std::abs(position.x - from.x) + std::abs(position.y - from.y) + std::abs(position.z - from.z);
        resting.set(self, moved <= 0.001);
    }

    inline void expireItems(Self<Read<Age>, Read<Position>, Read<DroppedItem>> self, Shared<Level> level,
                            Spawner spawner) {
        const auto [age, position, item] = *self;
        if (age.ticks >= 6000 || position.y < RangeOf(level->dimension).minY - 64) {
            spawner.remove(self);
        }
    }

    inline void pickUpItems(Self<ReadWrite<DroppedItem>, Read<Age>, Read<Position>, Read<ActorId>> self,
                            Change<StackChanged> changed, Shared<Level> level, SharedWrite<Outbox> outbox,
                            Spawner spawner) {
        const auto [item, age, position, id] = *self;
        if (age.ticks < item.pickupDelay) {
            return;
        }
        for (Session* player : level->players()) {
            const double dx = position.x - player->X(), dy = position.y - (player->Y() - 0.9),
                         dz = position.z - player->Z();
            if (player->Spectator() || player->Dead() || dx * dx + dy * dy + dz * dz > 1.5 * 1.5 ||
                level->server.HookItemPickup(*player, item.stack)) {
                continue;
            }
            const int left = player->Inventory().Give(item.stack);
            if (left == item.stack.count) {
                continue;
            }
            player->SendInventory();
            if (left == 0) {
                outbox->taken.push_back({id.value, player->Id()});
                spawner.remove(self);
            } else {
                item.stack.count = static_cast<uint16_t>(left);
                changed.put(self);
            }
            return;
        }
    }
}
