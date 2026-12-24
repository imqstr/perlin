#pragma once
#include "world/actor/system/System.hpp"

#include <cmath>

namespace perlin::server::actor {
    inline void enterWater(Self<Read<Position>, Has<Creature>> self, Change<InWater> water,
                           Shared<Level> level) {
        const auto [position] = *self;
        water.set(self, BlockLiquid(level->block(blockAt(position.x, position.y + 0.2, position.z))));
    }

    inline void slowInWater(Self<ReadWrite<Velocity>, Has<Creature, InWater>, Maybe<Swims>> self) {
        const auto [velocity] = *self;
        velocity.x *= 0.8;
        velocity.y = self.has<Swims>() ? velocity.y * 0.8 : velocity.y * 0.8 + 0.03;
        velocity.z *= 0.8;
    }

    inline void slowInAir(Self<ReadWrite<Velocity>, Has<Creature, Flies>, Without<InWater>> self) {
        const auto [velocity] = *self;
        velocity.x *= 0.91;
        velocity.y *= 0.91;
        velocity.z *= 0.91;
    }

    inline void fall(Self<ReadWrite<Velocity>, Has<Creature>, Without<InWater, Flies>> self) {
        const auto [velocity] = *self;
        velocity.y = (velocity.y - 0.08) * 0.98;
    }

    inline void moveThroughBlocks(
        Self<ReadWrite<Position>, ReadWrite<Velocity>, Has<Creature>, Maybe<OnGround>, Shape> self,
        Change<OnGround> ground, Change<Bumped> bumps, Shared<Level> level) {
        const auto [position, velocity] = *self;
        const auto body = bodyOf(self, self);
        const auto collides = [&](double x, double y, double z) {
            return level->collides(body, x, y, z);
        };
        const double x = position.x + velocity.x, y = position.y + velocity.y, z = position.z + velocity.z;
        const bool wasOnGround = self.has<OnGround>();
        bool onGround = false, bumped = false;
        if (!collides(position.x, y, position.z)) {
            position.y = y;
        } else {
            if (velocity.y < 0) {
                onGround = true;
                position.y = std::floor(y) + 1.0;
                if (collides(position.x, position.y, position.z)) {
                    position.y = std::floor(position.y + 0.5);
                }
            }
            velocity.y = 0;
        }
        if (!collides(x, position.y, position.z)) {
            position.x = x;
        } else {
            bumped = true;
            velocity.x = 0;
        }
        if (!collides(position.x, position.y, z)) {
            position.z = z;
        } else {
            bumped = true;
            velocity.z = 0;
        }
        ground.set(self, onGround);
        if (bumped) {
            bumps.put(self, {wasOnGround || onGround});
        } else {
            bumps.remove(self);
        }
    }

    inline void jumpOverBlock(Self<Read<Bumped>, Read<Position>, ReadWrite<Velocity>, Read<Goal>,
                                   Without<Flies>, Maybe<InWater>, Shape>
                                  self,
                              Change<Goal> goals, Shared<Level> level) {
        const auto [bump, position, velocity, goal] = *self;
        const bool inWater = self.has<InWater>();
        if (!bump.onFeet && !inWater) {
            return;
        }
        if (level->collides(bodyOf(self, self), position.x, position.y + 1.05, position.z)) {
            goals.remove(self);
        } else {
            velocity.y = inWater ? 0.12 : 0.42;
        }
    }

    inline void climbWalls(Self<Read<Bumped>, ReadWrite<Velocity>, Read<Goal>, Has<ClimbsWalls>> self) {
        const auto [bump, velocity, goal] = *self;
        velocity.y = 0.2;
    }

    inline void slowDown(Self<ReadWrite<Velocity>, Has<Creature>, Maybe<OnGround, Flies, InWater>> self) {
        const auto [velocity] = *self;
        const double friction = self.has<OnGround>()                       ? 0.546
                                : self.has<Flies>() || self.has<InWater>() ? 1.0
                                                                           : 0.91;
        velocity.x *= friction;
        velocity.z *= friction;
    }

    inline void fallOutOfWorld(Self<Read<Position>, ReadWrite<Health>, Has<Creature>> self) {
        const auto [position, health] = *self;
        if (position.y < kMinY - 64) {
            health.current = 0;
        }
    }
}
