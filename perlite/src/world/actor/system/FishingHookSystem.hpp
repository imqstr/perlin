#pragma once
#include "world/actor/system/System.hpp"
#include "protocol/Packets.hpp"
#include "world/actor/projectile/Fishing.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::actor {
    inline void checkHookOwner(Self<Read<FishingHook>, Read<Position>, Read<Shooter>> self,
                               Shared<Level> level, Spawner spawner) {
        const auto [hook, position, shooter] = *self;
        Session* owner = level->player(shooter.id);
        if (!owner || owner->Dead() || owner->Spectator() || owner->Visitor() ||
            !fishing::withinLine(position, *owner) || !fishing::activeRod(*owner, hook) ||
            !fishing::reachesWorld(*level, position)) {
            spawner.remove(self);
        }
    }

    inline void followHookedMob(Self<Read<FishingHook>, ReadWrite<Position>, ReadWrite<Velocity>,
                                     Read<Shooter>, Maybe<Dying, Creature>, Shape>
                                    self,
                                Reach<Position> positions, Shared<Level> level, Shared<Roster> roster,
                                Spawner spawner, EndTurn endTurn) {
        const auto [hook, position, velocity, shooter] = *self;
        if (!hook.hooked) {
            return;
        }
        const auto mob = roster->find(hook.hooked);
        if (mob == entt::null || self.has<Dying>(mob) || !self.has<Creature>(mob)) {
            spawner.remove(self);
            return;
        }
        position = *positions.find<Position>(mob);
        position.y += bodyOf(self, mob).height * 0.6;
        velocity = {};
        if (!fishing::withinLine(position, *level->player(shooter.id)) ||
            !fishing::reachesWorld(*level, position)) {
            spawner.remove(self);
            return;
        }
        endTurn();
    }

    inline void holdStuckHook(Self<Read<Position>, Read<Stuck>, Read<FishingHook>> self, Change<Stuck> stuck,
                              Shared<Level> level, EndTurn endTurn) {
        const auto [position, resting, hook] = *self;
        if (level->solidBlock(position.x, position.y, position.z)) {
            endTurn();
        } else {
            stuck.remove(self);
        }
    }

    // A hook in the water waits for a fish, and then a short time for the player to pull.
    inline void floatHook(Self<ReadWrite<FishingHook>, ReadWrite<Position>, ReadWrite<Velocity>,
                               Read<Shooter>, Read<ActorId>, Has<InWater>>
                              self,
                          Change<InWater> water, Shared<Level> level, SharedWrite<Random> random,
                          SharedWrite<Outbox> outbox, EndTurn endTurn) {
        using Event = proto::EntityEventPacketEventId;
        const auto [hook, position, velocity, shooter, id] = *self;
        auto at = blockAt(position);
        if (!fishing::water(*level, at)) {
            water.remove(self);
            hook.waitTicks = hook.biteTicks = 0;
            return;
        }
        endTurn();
        for (int i = 0; i < 8; ++i) {
            const Block above{at.x, at.y + 1, at.z};
            if (!fishing::reachesWorld(*level, above) || !fishing::water(*level, above)) {
                break;
            }
            at = above;
        }
        position.y = at.y + (hook.biteTicks > 0 ? 0.48 : 0.86);
        velocity = {};
        const ItemStack& rod = *fishing::activeRod(*level->player(shooter.id), hook);
        if (hook.biteTicks > 0 ? --hook.biteTicks == 0 : hook.waitTicks <= 0) {
            fishing::wait(hook, rod, *random);
        } else if (hook.biteTicks == 0) {
            hook.waitTicks = std::max(0, hook.waitTicks - (level->server.weather.Raining() ? 2 : 1));
            if (hook.waitTicks == 0) {
                hook.biteTicks = random->pick(20, 40);
                outbox->events.push_back({id.value, static_cast<int>(Event::FishHookHook)});
                for (Session* player : level->players()) {
                    player->PlaySoundTo("random.splash", position.x, position.y, position.z, 0.7f, 1.0f);
                }
            } else if (hook.waitTicks <= 20 && hook.waitTicks % 5 == 0) {
                outbox->events.push_back({id.value, static_cast<int>(Event::FishHookTease)});
            }
        }
    }

    inline void
    flyHook(Self<ReadWrite<FishingHook>, ReadWrite<Position>, ReadWrite<Velocity>, Read<Shooter>,
                 Read<ActorId>, Read<Age>, Maybe<Creature, Dying, Health, Position, ActorId>, Shape>
                self,
            Change<InWater> water, Change<Stuck> stuck, Shared<Level> level, Everyone everyone,
            SharedWrite<Random> random, SharedWrite<Outbox> outbox, Spawner spawner, EndTurn endTurn) {
        const auto [hook, position, velocity, shooter, id, age] = *self;
        endTurn();
        const Velocity way = velocity;
        const Position from = position;
        const double length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
        const int steps = std::clamp(static_cast<int>(std::ceil(length * 8)), 1, 64);
        for (int i = 1; i <= steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const Position here{from.x + way.x * t, from.y + way.y * t, from.z + way.z * t};
            const auto at = blockAt(here.x, here.y, here.z);
            if (!fishing::reachesWorld(*level, at)) {
                spawner.remove(self);
                return;
            }
            if (BlockSolid(level->block(at))) {
                position = here;
                velocity = {};
                stuck.put(self);
                return;
            }
            if (fishing::water(*level, at)) {
                position = {here.x, at.y + 0.86, here.z};
                velocity = {};
                water.put(self);
                fishing::wait(hook, *fishing::activeRod(*level->player(shooter.id), hook), *random);
                outbox->events.push_back(
                    {id.value, static_cast<int>(proto::EntityEventPacketEventId::FishHookBubble)});
                return;
            }
            everyone.each([&](entt::entity mob) {
                if (hook.hooked || !self.has<Creature>(mob) || self.has<Dying>(mob) ||
                    self.find<Health>(mob)->current <= 0) {
                    return;
                }
                const auto body = bodyOf(self, mob);
                const auto& there = *self.find<Position>(mob);
                const double reach = body.width * 0.5 + 0.125;
                if (std::abs(here.x - there.x) <= reach && std::abs(here.z - there.z) <= reach &&
                    here.y >= there.y - 0.125 && here.y <= there.y + body.height + 0.125) {
                    hook.hooked = self.find<ActorId>(mob)->value;
                }
            });
            if (hook.hooked) {
                position = here;
                velocity = {};
                return;
            }
        }
        position = {from.x + way.x, from.y + way.y, from.z + way.z};
        velocity = {way.x * 0.92, (way.y - 0.03) * 0.92, way.z * 0.92};
        if (age.ticks > 1200) {
            spawner.remove(self);
        }
    }
}
