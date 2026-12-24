#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/projectile/HitPoint.hpp"
#include "world/actor/projectile/ProjectileRules.hpp"
#include "world/actor/projectile/Shooters.hpp"

namespace perlin::server::actor {
    inline void hitWithTrident(Self<Read<Impact>, Read<ImpactDamage>, ReadWrite<Trident>, ReadWrite<Position>,
                                    ReadWrite<Velocity>, Read<Shooter>, Maybe<Position>, Shape>
                                   self,
                               Change<Impact> impacts, Change<Pushed> pushed, Shared<Level> level,
                               Shooters shooters, Combat combat, EndTurn endTurn) {
        const auto [impact, power, trident, position, velocity, shot] = *self;
        if (!impact.player && impact.body == entt::null) {
            return;
        }
        endTurn();
        const Impact target = impact;
        impacts.remove(self);
        const Velocity way = velocity;
        const auto hit = hitPoint(position, way, target.t);
        const auto shooter = shooters.of(shot);
        const auto damage = [&](double x, double feet, double head, double z) {
            return projectile_rules::TridentDamage(flightDamage(power, hit.length), trident.impaling,
                                                   level->server.WetAt(level->dimension, x, feet, head, z));
        };
        if (target.player) {
            Session& player = *level->player(target.player);
            const float dealt = damage(player.X(), player.Y() - kEyeHeight, player.Y(), player.Z());
            if (shooters.mayHarm(shooter, player)) {
                player.Damage(dealt, Session::DamageCause::Projectile, hit.fromX, hit.fromZ, shooter.name,
                              shooter.player, 0.4f);
            }
        } else {
            const auto& feet = *self.find<Position>(target.body);
            const float dealt = damage(feet.x, feet.y, feet.y + bodyOf(self, target.body).height, feet.z);
            combat.hurt(target.body, {dealt, hit.fromX, hit.fromZ, shooter.player});
        }
        position = {hit.x, hit.y, hit.z};
        velocity = {-way.x * 0.01, 0.1, -way.z * 0.01};
        trident.spent = true;
        trident.returning = trident.loyalty > 0;
        pushed.put(self);
        if (shooter.player) {
            shooter.player->PlaySound("BowHit", hit.x, hit.y, hit.z);
        }
    }
}
