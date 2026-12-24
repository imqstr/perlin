#pragma once
#include "world/actor/system/System.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace perlin::server::actor {
    inline void approachTarget(Self<Read<Target>, Has<Creature>, Without<Bow, Fuse, Decided>, Thinking> self,
                               Change<Goal> goals, Change<Patience> patience, Shared<Level> level) {
        const auto [target] = *self;
        const Session& player = *level->player(target.player);
        goals.put(self, {player.X(), player.Y(), player.Z()});
        patience.put(self, {20});
    }

    inline void
    strikeTarget(Self<Read<Target>, Read<Melee>, Read<Position>, Read<Definition>, Read<ActorId>,
                      Without<Bow, Fuse, Decided, AttackCooldown>, Maybe<AttackDamage>, Shape, Thinking>
                     self,
                 Change<AttackCooldown> cooldowns, Shared<Level> level, SharedWrite<Outbox> outbox) {
        constexpr int kSwingArms = 4;
        const auto [target, melee, position, definition, id] = *self;
        Session& player = *level->player(target.player);
        const auto body = bodyOf(self, self);
        const double dx = player.X() - position.x, dz = player.Z() - position.z,
                     dy = (player.Y() - kEyeHeight) - position.y;
        const auto* own = self.find<AttackDamage>();
        float damage = own ? own->amount : definition.def->damage;
        if (melee.reach <= 0 || damage <= 0 || std::abs(dy) >= 2.0 ||
            std::sqrt(dx * dx + dz * dz) >= (body.width + 0.9) * melee.reach + 0.5 ||
            !level->sees(position, body.height, player.X(), player.Y(), player.Z())) {
            return;
        }
        if (level->difficulty() == 1) {
            damage = std::min(damage / 2.0f + 1.0f, damage);
        } else if (level->difficulty() == 3) {
            damage *= 1.5f;
        }
        player.Damage(damage, Session::DamageCause::Mob, position.x, position.z, definition.def->id);
        if (melee.cooldown > 0) {
            cooldowns.put(self, {melee.cooldown});
        }
        outbox->events.push_back({id.value, kSwingArms});
    }

    inline void watchTarget(Self<Read<Target>, Read<Melee>, Read<Position>, Read<Definition>,
                                 ReadWrite<Rotation>, ReadWrite<Pace>, Without<Decided>, Thinking>
                                self,
                            Shared<Level> level) {
        const auto [target, melee, position, definition, rotation, pace] = *self;
        const Session* player = level->player(target.player);
        if (!player) {
            return; // the blow of this tick threw the player out
        }
        const double dx = player->X() - position.x, dz = player->Z() - position.z,
                     dy = (player->Y() - kEyeHeight) - position.y;
        const double distance = std::sqrt(dx * dx + dz * dz);
        pace.speed *= melee.chaseSpeed;
        rotation.headYaw = static_cast<float>(std::atan2(-dx, dz) * 180.0 / std::numbers::pi);
        rotation.pitch = static_cast<float>(
            -std::atan2(dy + kEyeHeight - definition.def->height * 0.85, std::max(0.01, distance)) * 180.0 /
            std::numbers::pi);
    }

    inline void coolDownAttack(Self<ReadWrite<AttackCooldown>, Thinking> self,
                               Change<AttackCooldown> cooldowns) {
        const auto [cooldown] = *self;
        if (--cooldown.ticks <= 0) {
            cooldowns.remove(self);
        }
    }
}
