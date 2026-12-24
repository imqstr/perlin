#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/projectile/HitPoint.hpp"
#include "world/actor/projectile/Shooters.hpp"

#include <algorithm>

namespace perlin::server::actor {
    // Whatever does not stick breaks where it hits; what follows from that is up to the Landed systems.
    inline void
    breakOnImpact(Self<Read<Impact>, Read<Projectile>, Read<Position>, Read<Velocity>, Read<Shooter>,
                       Without<ImpactDamage>, Maybe<BurstsWind, EndCrystal, Dragon, HurtBySnow>>
                      self,
                  Reach<Velocity> velocities, Change<Impact> impacts, Change<Landed> landed,
                  Shared<Level> level, Shooters shooters, Combat combat) {
        const auto [impact, projectile, position, velocity, shot] = *self;
        const Impact target = impact;
        const Velocity way = velocity;
        const auto& flight = projectile.flight;
        const auto hit = hitPoint(position, way, target.t);
        impacts.remove(self);
        if (!target.player && target.body == entt::null) {
            landed.put(self, {hit.x - way.x * 0.001, hit.y - way.y * 0.001, hit.z - way.z * 0.001});
            return;
        }
        landed.put(self, {hit.x, hit.y, hit.z});
        const auto shooter = shooters.of(shot);
        if (target.player) {
            Session& player = *level->player(target.player);
            if (!shooters.mayHarm(shooter, player)) {
                return;
            }
            if (self.has<BurstsWind>()) {
                player.Damage(1.0f, Session::DamageCause::Projectile, hit.fromX, hit.fromZ, shooter.name,
                              shooter.player, 0.0f);
            } else if (flight.shoves && flight.push > 0 && player.GameMode() != 1) {
                player.SetVelocity(way.x / hit.flat * flight.push, 0.3, way.z / hit.flat * flight.push);
            }
            return;
        }
        if (self.has<BurstsWind>()) {
            combat.hurt(target.body, {1.0f, hit.fromX, hit.fromZ, shooter.player, 0.0f});
        }
        if (!flight.shoves) {
            return;
        }
        if (self.has<EndCrystal>(target.body)) {
            combat.destroyCrystal(target.body, shooter.player);
        } else if (!self.has<Dragon>(target.body)) {
            if (flight.snowDamage > 0 && self.has<HurtBySnow>(target.body)) {
                combat.hurt(target.body, {flight.snowDamage, hit.fromX, hit.fromZ, shooter.player});
            }
            auto& pushed = *velocities.find<Velocity>(target.body);
            pushed.x += way.x / hit.flat * flight.push;
            pushed.z += way.z / hit.flat * flight.push;
            pushed.y = std::max(pushed.y, 0.3);
        }
    }
}
