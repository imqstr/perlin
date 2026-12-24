#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/projectile/Facing.hpp"
#include "world/actor/projectile/Retrieval.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::actor {
    // The thrower may have joined again under another id.
    inline void findThrower(Self<Read<Trident>, ReadWrite<Shooter>> self, Shared<Level> level) {
        const auto [trident, shooter] = *self;
        if (shooter.account.empty()) {
            return;
        }
        shooter.id = 0;
        for (const Session* player : level->players()) {
            if (player->StorageId() == shooter.account) {
                shooter.id = player->Id();
                return;
            }
        }
    }

    inline void returnToThrower(Self<ReadWrite<Trident>, Read<Shooter>, Read<Age>, ReadWrite<Position>,
                                     ReadWrite<Velocity>, ReadWrite<Rotation>, Maybe<Stuck, Recoverable>>
                                    self,
                                Change<Stuck> stuck, Shared<Level> level, Retrieval retrieval,
                                Spawner spawner, EndTurn endTurn) {
        constexpr int kRestTicks = 5, kGiveUpTicks = 1200;
        const auto [trident, shooter, age, position, velocity, rotation] = *self;
        const auto* resting = self.find<Stuck>();
        if (trident.loyalty <= 0 || (!trident.returning && !(resting && resting->ticks >= kRestTicks))) {
            return;
        }
        Session* thrower = level->player(shooter.id);
        const bool waits = !thrower || thrower->Dead() || thrower->Spectator();
        if (waits && !trident.returning) {
            return;
        }
        endTurn();
        double dx = 0, dy = 0, dz = 0, distance = 0;
        if (!waits) {
            trident.returning = true;
            stuck.remove(self);
            dx = thrower->X() - position.x;
            dy = thrower->Y() - 0.6 - position.y;
            dz = thrower->Z() - position.z;
            distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance < 1.0) {
                if (!self.has<Recoverable>()) {
                    spawner.remove(self);
                    return;
                }
                if (retrieval.collect(self, *thrower)) {
                    return;
                }
            }
        }
        if (waits || distance < 1.0) {
            velocity = {};
            if (age.ticks > kGiveUpTicks) {
                retrieval.expire(self);
            }
            return;
        }
        const double speed = std::min(distance, 0.7 + 0.35 * trident.loyalty);
        velocity = {dx / distance * speed, dy / distance * speed, dz / distance * speed};
        position = {position.x + velocity.x, position.y + velocity.y, position.z + velocity.z};
        face(rotation, {dx, dy, dz});
    }
}
