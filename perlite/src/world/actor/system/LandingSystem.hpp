#pragma once
#include "world/actor/combat/Potions.hpp"
#include "world/actor/mob/MobItems.hpp"
#include "world/actor/projectile/Clouds.hpp"
#include "world/actor/projectile/FireworkRules.hpp"
#include "world/actor/projectile/PotionEffects.hpp"
#include "world/actor/projectile/ProjectileRules.hpp"
#include "world/actor/projectile/Shooters.hpp"
#include "world/actor/projectile/WindBurst.hpp"
#include "world/actor/system/System.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace perlin::server::actor {
    inline void burstOnTime(Self<Read<Firework>, Read<Age>, Read<Position>> self, Change<Landed> landed) {
        const auto [firework, age, position] = *self;
        if (age.ticks >= std::max(1, firework.lifetime)) {
            landed.put(self, {position.x, position.y, position.z});
        }
    }

    inline void splashEgg(Self<Read<Landed>, Has<HatchesChicks>> self, Shared<Level> level,
                          SharedWrite<Random> random, Spawner spawner) {
        constexpr int kCrackedEgg = 16398;
        const auto [at] = *self;
        const int item = stackOf("minecraft:egg", 1).networkId << 16;
        for (Session* player : level->players()) {
            for (int i = 0; i < 6; ++i) {
                player->SendLevelEvent(kCrackedEgg, at.x, at.y, at.z, item);
            }
        }
        if (!random->oneIn(8)) {
            return;
        }
        for (int chicks = random->oneIn(32) ? 4 : 1; chicks > 0; --chicks) {
            if (const auto chick = spawner.mob("minecraft:chicken", at.x, at.y, at.z)) {
                chick.emplace<Baby>();
            }
        }
    }

    inline void splashSnowball(Self<Read<Landed>, Read<Projectile>> self, Shared<Level> level) {
        constexpr int kSnowPuff = 16399;
        const auto [at, projectile] = *self;
        if (projectile.flight.snowDamage <= 0) {
            return;
        }
        for (Session* player : level->players()) {
            for (int i = 0; i < 6; ++i) {
                player->SendLevelEvent(kSnowPuff, at.x, at.y, at.z);
            }
        }
    }

    inline void teleportShooter(Self<Read<Landed>, Read<Shooter>, Has<TeleportsShooter>> self,
                                Shared<Level> level, SharedWrite<Random> random, Spawner spawner) {
        const auto [at, shooter] = *self;
        Session* player = level->player(shooter.id);
        if (!player || player->Dead()) {
            return;
        }
        player->Teleport(at.x, at.y + kEyeHeight, at.z);
        if (!player->Creative()) {
            player->Damage(5.0f, Session::DamageCause::Fall, at.x, at.z);
        }
        if (random->oneIn(20)) {
            spawner.mob("minecraft:endermite", at.x, at.y, at.z);
        }
        level->sound("Teleport", at.x, at.y, at.z);
    }

    inline void leaveBreath(Self<Read<Landed>, Read<Shooter>, Has<LeavesBreath>> self, Shared<Level> level,
                            SharedWrite<Clouds> clouds) {
        const auto [at, shooter] = *self;
        clouds->clouds.push_back({.x = at.x,
                                  .y = at.y,
                                  .z = at.z,
                                  .radius = 3.0f,
                                  .growth = 4.0f / 600.0f,
                                  .duration = 600,
                                  .owner = shooter.id});
        for (Session* player : level->players()) {
            player->SpawnParticle("minecraft:dragon_breath_fire", at.x, at.y, at.z);
        }
    }

    inline void burstWind(
        Self<Read<Landed>, Read<Shooter>, Has<BurstsWind>, Maybe<Creature, Dragon, Dying, Position>, Shape>
            self,
        Reach<Velocity> velocities, Change<Pushed> pushed, Shared<Level> level, Everyone everyone) {
        const auto [at, shooter] = *self;
        level->server.redstone.Blow(level->dimension, at.x, at.y, at.z);
        const Position origin{at.x, at.y - 0.25, at.z};
        const float height = bodyOf(self, self).height;
        pushPlayers(*level, at, origin, height, shooter.id);
        everyone.each([&](entt::entity mob) {
            if (!self.has<Creature>(mob) || self.has<Dying>(mob) || self.has<Dragon>(mob)) {
                return;
            }
            const auto& there = *self.find<Position>(mob);
            if (std::hypot(there.x - at.x, there.z - at.z) > projectile_rules::WindRadius) {
                return;
            }
            const double y = there.y + bodyOf(self, mob).height * 0.85;
            const auto impulse = projectile_rules::WindImpulse(
                there.x - at.x, y - at.y, there.z - at.z,
                level->sees(origin, height, there.x, y, there.z) ? 1.0 : 0.0, 0.0);
            if (impulse[0] || impulse[1] || impulse[2]) {
                auto& velocity = *velocities.find<Velocity>(mob);
                velocity.x += impulse[0];
                velocity.y += impulse[1];
                velocity.z += impulse[2];
                pushed.put(mob);
            }
        });
        for (Session* player : level->players()) {
            player->SpawnParticle("minecraft:wind_explosion_emitter", at.x, at.y, at.z);
            player->PlaySoundTo("wind_charge.burst", at.x, at.y, at.z, 1.0f, 1.0f);
        }
    }

    inline void burstFirework(Self<Read<Landed>, Read<Firework>, Read<Shooter>, Read<ActorId>,
                                   Maybe<Creature, Dying, Position>, Shape>
                                  self,
                              Shared<Level> level, SharedWrite<Outbox> outbox, Neighbours neighbours,
                              Shooters shooters, Combat combat) {
        constexpr int kExplode = 25;
        const auto [at, firework, shot, id] = *self;
        const auto shooter = shooters.of(shot);
        const fireworks::Spec spec{1, firework.stars};
        const Position origin{at.x, at.y - 0.2, at.z};
        const float height = bodyOf(self, self).height;
        const auto damageAt = [&](double x, double y, double z) {
            const double distance =
                std::sqrt(std::pow(x - at.x, 2) + std::pow(y - at.y, 2) + std::pow(z - at.z, 2));
            return fireworks::Damage(spec, distance);
        };
        for (Session* player : level->players()) {
            if (!player->Dead() && !player->Spectator() && shooters.mayHarm(shooter, *player)) {
                const float damage = damageAt(player->X(), player->Y() - 0.6, player->Z());
                if (damage > 0 && level->sees(origin, height, player->X(), player->Y(), player->Z())) {
                    player->Damage(damage, Session::DamageCause::Explosion, at.x, at.z,
                                   shooter.player ? shooter.name : std::string(), shooter.player, 0.0f);
                }
            }
            player->PlaySoundTo("firework.blast", at.x, at.y, at.z, 1.0f, 1.0f);
        }
        outbox->events.push_back({id.value, kExplode});
        neighbours.within(at.x, at.z, 5.0, [&](entt::entity mob) {
            if (!self.has<Creature>(mob) || self.has<Dying>(mob)) {
                return;
            }
            const auto& there = *self.find<Position>(mob);
            const double y = there.y + bodyOf(self, mob).height * 0.5;
            const float damage = damageAt(there.x, y, there.z);
            if (damage > 0 && level->sees(origin, height, there.x, y, there.z)) {
                combat.hurt(mob, {damage, at.x, at.z, shooter.player, 0.0f});
            }
        });
    }

    inline void breakBottle(const Level& level, const Landed& at) {
        constexpr int kSplash = 2002, kBlue = 0x385DC6;
        for (Session* player : level.players()) {
            player->PlaySound("Glass", at.x, at.y, at.z);
            player->SendLevelEvent(kSplash, at.x, at.y, at.z, kBlue);
        }
    }

    inline void leavePotionCloud(Self<Read<Landed>, Read<Potion>, Read<Shooter>, Has<LeavesPotionCloud>> self,
                                 Shared<Level> level, SharedWrite<Clouds> clouds) {
        const auto [at, potion, shooter] = *self;
        if (std::ranges::find(potions::kEffects, potion.meta, &potions::Effect::meta) !=
            std::ranges::end(potions::kEffects)) {
            clouds->clouds.push_back({.x = at.x,
                                      .y = at.y,
                                      .z = at.z,
                                      .radius = potions::CloudInitialRadius,
                                      .growth = -potions::CloudInitialRadius / potions::CloudDuration,
                                      .duration = potions::CloudWait + potions::CloudDuration,
                                      .owner = shooter.id,
                                      .potion = potion.meta});
        }
        breakBottle(*level, at);
    }

    inline void splashPotion(Self<Read<Landed>, Read<Potion>, Read<Shooter>, Has<SplashesPotion>,
                                  Maybe<Creature, Dying, Position>, Shape>
                                 self,
                             Shared<Level> level, Neighbours neighbours, Shooters shooters, Potions potions) {
        constexpr double kRadius = 4.0;
        const auto [at, potion, shot] = *self;
        const Position origin{at.x, at.y - 0.2, at.z};
        const float height = bodyOf(self, self).height;
        const auto touchAt = [&](double dx, double dy, double dz) {
            const double strength = std::max(0.0, 1.0 - std::sqrt(dx * dx + dy * dy + dz * dz) / kRadius);
            return PotionTouch{potion.meta, strength * 0.75, strength, at.x, at.z};
        };
        for (Session* player : level->players()) {
            if (player->Dead() || player->Spectator()) {
                continue;
            }
            const auto touch = touchAt(player->X() - at.x, player->Y() - 0.6 - at.y, player->Z() - at.z);
            if (touch.instantScale > 0 &&
                level->sees(origin, height, player->X(), player->Y(), player->Z())) {
                potions.touch(*player, touch, shot.id);
            }
        }
        Session* shooter = shooters.of(shot).player;
        neighbours.within(at.x, at.z, kRadius, [&](entt::entity mob) {
            if (!self.has<Creature>(mob) || self.has<Dying>(mob)) {
                return;
            }
            const auto& there = *self.find<Position>(mob);
            const double dy = there.y + bodyOf(self, mob).height * 0.5 - at.y;
            const auto touch = touchAt(there.x - at.x, dy, there.z - at.z);
            if (touch.instantScale > 0 && level->sees(origin, height, there.x, at.y + dy, there.z)) {
                potions.touch(mob, touch, shooter);
            }
        });
        breakBottle(*level, at);
    }

    inline void dropExperience(Self<Read<Landed>, Has<DropsExperience>> self, Shared<Level> level,
                               SharedWrite<Random> random, Spawner spawner) {
        const auto [at] = *self;
        const int first = random->below(5), second = random->below(5);
        spawner.experience(at.x, at.y, at.z, 3 + first + second);
        breakBottle(*level, at);
    }

    inline void removeLanded(Self<Read<Landed>> self, Spawner spawner) {
        spawner.remove(self);
    }
}
