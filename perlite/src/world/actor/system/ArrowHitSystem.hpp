#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/combat/Potions.hpp"
#include "world/actor/projectile/HitPoint.hpp"
#include "world/actor/projectile/PotionEffects.hpp"
#include "world/actor/projectile/Shooters.hpp"

namespace perlin::server::actor {
    inline void hitWithArrow(
        Self<Read<Impact>, Read<ImpactDamage>, ReadWrite<Position>, ReadWrite<Velocity>, Read<Shooter>,
             Read<Potion>, Without<Trident>, Maybe<Critical, Punch, Flame, Dragon, Sitting, Dying, ActorId>>
            self,
        Reach<Piercing> piercings, Change<Impact> impacts, Change<Pushed> pushed, Shared<Level> level,
        SharedWrite<Random> random, Shooters shooters, Combat combat, Potions potions, Spawner spawner,
        EndTurn endTurn) {
        constexpr double kTipDuration = 0.125;
        constexpr int kFlameSeconds = 5, kFlameTicks = 100;
        const auto [impact, power, position, velocity, shot, tip] = *self;
        if (!impact.player && impact.body == entt::null) {
            return;
        }
        endTurn();
        const Impact target = impact;
        impacts.remove(self);
        const Velocity way = velocity;
        const auto hit = hitPoint(position, way, target.t);
        const auto shooter = shooters.of(shot);
        auto* piercing = piercings.find<Piercing>(self);
        const auto* punch = self.find<Punch>();
        const float knockback = 0.4f + 0.5f * static_cast<float>(punch ? punch->level : 0);
        const PotionTouch potion{potions::ArrowPotion(tip.meta), kTipDuration, 1.0, hit.x, hit.z};
        float damage = flightDamage(power, hit.length);
        if (self.has<Critical>() && power.fixed <= 0) {
            damage += static_cast<float>(random->below(static_cast<int>(damage / 2.0f + 2.0f)));
        }
        bool dealt = false;
        uint64_t victim = target.player;
        if (target.player) {
            Session& player = *level->player(target.player);
            dealt = shooters.mayHarm(shooter, player) &&
                    player.Damage(damage, Session::DamageCause::Projectile, hit.fromX, hit.fromZ,
                                  shooter.name, shooter.player, knockback, piercing != nullptr);
            if (dealt && self.has<Flame>()) {
                player.SetOnFire(kFlameSeconds);
            }
            if (dealt && !player.Dead()) {
                potions.touch(player, potion, shot.id);
            }
        } else {
            victim = self.find<ActorId>(target.body)->value;
            dealt = !(self.has<Dragon, Sitting>(target.body)) &&
                    combat.hurt(target.body, {damage, hit.fromX, hit.fromZ, shooter.player, knockback});
            if (dealt && self.has<Flame>() && !self.has<Dying>(target.body)) {
                combat.ignite(target.body, kFlameTicks);
            }
            if (dealt && !self.has<Dying>(target.body)) {
                potions.touch(target.body, potion, shooter.player);
            }
        }
        if (!dealt) {
            position = {hit.x - way.x * 0.05, hit.y - way.y * 0.05, hit.z - way.z * 0.05};
            velocity = {way.x * -0.1, way.y * -0.1, way.z * -0.1};
            pushed.put(self);
            return;
        }
        if (shooter.player) {
            shooter.player->PlaySound("BowHit", hit.x, hit.y, hit.z);
        }
        if (!piercing || piercing->remaining <= 0) {
            spawner.remove(self);
            return;
        }
        piercing->hit.push_back(victim);
        --piercing->remaining;
        position = {hit.x + way.x * 0.001, hit.y + way.y * 0.001, hit.z + way.z * 0.001};
    }
}
