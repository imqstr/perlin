#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/projectile/Sweep.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::actor {
    // Finds what the projectile meets first on its way in this tick, a body or a block.
    inline void findImpact(
        Self<Read<Projectile>, Read<Position>, Read<Velocity>, Read<Age>, Read<Shooter>, Without<Landed>,
             Maybe<Trident, Piercing, Creature, EndCrystal, Dying, Position, ActorId>, Shape>
            self,
        Change<Impact> impacts, Shared<Level> level, Everyone everyone) {
        constexpr double kReach = 0.3;
        constexpr int kLeavesShooterTicks = 5;
        const auto [projectile, position, velocity, age, shooter] = *self;
        const auto& flight = projectile.flight;
        Impact first{.t = 2.0};
        const double length =
            std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z);
        if (length > 1e-9) {
            first.t = enterBlock(*level, position, velocity).value_or(first.t);
        }
        const auto* trident = self.find<Trident>();
        if (flight.meetsBodies && !(trident && trident->spent)) {
            const auto* piercing = self.find<Piercing>();
            const auto passes = [&](uint64_t id) {
                return (piercing && std::ranges::find(piercing->hit, id) != piercing->hit.end()) ||
                       (id == shooter.id && (age.ticks < kLeavesShooterTicks || flight.sparesShooter));
            };
            const auto meet = [&](const Position& feet, double halfWidth, double height) {
                const auto t =
                    enterBox(position, velocity, {feet.x - halfWidth, feet.y - kReach, feet.z - halfWidth},
                             {feet.x + halfWidth, feet.y + height + kReach, feet.z + halfWidth});
                if (!t || *t >= first.t) {
                    return false;
                }
                first.t = *t;
                return true;
            };
            for (const Session* player : level->players()) {
                if (!player->Spectator() && !player->Dead() && !passes(player->Id()) &&
                    meet({player->X(), player->Y() - kEyeHeight, player->Z()}, 0.3 + kReach, 1.8)) {
                    first.player = player->Id();
                }
            }
            everyone.each([&](entt::entity other) {
                const bool crystal = self.has<EndCrystal>(other);
                if (!(crystal ? flight.meetsCrystals : self.has<Creature>(other)) || self.has<Dying>(other) ||
                    passes(self.find<ActorId>(other)->value)) {
                    return;
                }
                const auto& there = *self.find<Position>(other);
                if (std::abs(there.x - position.x) > length + 4 ||
                    std::abs(there.z - position.z) > length + 4) {
                    return;
                }
                const auto body = bodyOf(self, other);
                if (meet(there, body.width * 0.5 + kReach, body.height)) {
                    first.body = other;
                    first.player = 0;
                }
            });
        }
        if (first.t <= 1.0) {
            impacts.put(self, first);
        } else {
            impacts.remove(self);
        }
    }
}
