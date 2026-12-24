#pragma once
#include "world/actor/projectile/Facing.hpp"
#include "world/actor/projectile/Retrieval.hpp"
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void flyProjectiles(
        Self<Read<Projectile>, ReadWrite<Position>, ReadWrite<Velocity>, ReadWrite<Rotation>, Without<Landed>>
            self,
        Reach<Trident> tridents, Shared<Level> level, Spawner spawner) {
        const auto [projectile, position, velocity, rotation] = *self;
        const auto& flight = projectile.flight;
        position = {position.x + velocity.x, position.y + velocity.y, position.z + velocity.z};
        const bool water = BlockLiquid(level->block(blockAt(position)));
        const double drag = water ? flight.waterDrag : flight.drag;
        velocity = {velocity.x * drag, velocity.y * drag - flight.gravity, velocity.z * drag};
        face(rotation, velocity);
        if (position.y >= RangeOf(level->dimension).minY - 64) {
            return;
        }
        if (auto* trident = tridents.find<Trident>(self); trident && trident->loyalty > 0) {
            trident->returning = true;
        } else {
            spawner.remove(self);
        }
    }

    inline void expireProjectiles(Self<Read<Projectile>, Read<Age>, Without<Landed>> self,
                                  Retrieval retrieval) {
        const auto [projectile, age] = *self;
        if (age.ticks > 1200) {
            retrieval.expire(self);
        }
    }
}
