#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/misc/SmallBodyMotion.hpp"
#include "world/inventory/Durability.hpp"

#include <cmath>

namespace perlin::server::actor {
    // An orb flies to the nearest player and turns into experience there, or into repairs first.
    inline void followPlayer(
        Self<Read<ExperienceOrb>, Read<Age>, Read<Position>, ReadWrite<Velocity>, Read<ActorId>> self,
        Shared<Level> level, SharedWrite<Random> random, SharedWrite<Outbox> outbox, Spawner spawner) {
        const auto [orb, age, position, velocity, id] = *self;
        if (age.ticks > 6000 || position.y < kMinY - 64) {
            spawner.remove(self);
            return;
        }
        Session* nearest = nullptr;
        double nearestDistance = 8.0 * 8.0;
        for (Session* player : level->players()) {
            if (player->Spectator() || player->Dead()) {
                continue;
            }
            const double dx = player->X() - position.x, dy = (player->Y() - 1.0) - position.y,
                         dz = player->Z() - position.z;
            const double distance = dx * dx + dy * dy + dz * dz;
            if (distance < nearestDistance) {
                nearestDistance = distance;
                nearest = player;
            }
        }
        if (!nearest || age.ticks <= 10) {
            return;
        }
        const double dx = nearest->X() - position.x, dy = (nearest->Y() - 1.0) - position.y,
                     dz = nearest->Z() - position.z;
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance < 1.25) {
            const int points = durability::Mend(nearest->Inventory(), orb.value, random->engine);
            if (points != orb.value) {
                nearest->SendInventory();
            }
            nearest->AddExperience(points);
            outbox->taken.push_back({id.value, nearest->Id()});
            spawner.remove(self);
            return;
        }
        const double closeness = 1.0 - distance / 8.0;
        const double pull = closeness * closeness * 0.1;
        velocity.x += dx / distance * pull;
        velocity.y += dy / distance * pull;
        velocity.z += dz / distance * pull;
    }

    inline void moveOrbs(Self<Read<ExperienceOrb>, ReadWrite<Position>, ReadWrite<Velocity>> self,
                         Change<OnGround> ground, Shared<Level> level) {
        const auto [orb, position, velocity] = *self;
        velocity.y -= 0.03;
        const bool grounded = moveSmallBody(*level, position, velocity, 0.05);
        ground.set(self, grounded);
        velocity.x *= grounded ? 0.6 : 0.98;
        velocity.y *= 0.98;
        velocity.z *= grounded ? 0.6 : 0.98;
    }
}
