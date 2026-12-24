#pragma once
#include "world/actor/system/System.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace perlin::server::actor {
    inline void steer(Self<Read<Goal>, Read<Position>, Read<Pace>, ReadWrite<Velocity>, ReadWrite<Rotation>,
                           Maybe<Target, GroundPath, MoveOrder, Flies, Swims, InWater, OnGround>>
                          self,
                      Change<Goal> goals) {
        const auto [goal, position, pace, velocity, rotation] = *self;
        const bool flies = self.has<Flies>(), swims = self.has<Swims>(), inWater = self.has<InWater>();
        const bool ordered = self.has<MoveOrder>(), chases = self.has<Target>();
        if (swims && !inWater && !ordered) {
            return;
        }
        const bool floats = flies || (swims && inWater);
        const double dx = goal.nextX - position.x, dz = goal.nextZ - position.z;
        const double distance = std::sqrt(dx * dx + dz * dz);
        if (distance < 0.5 && !chases && !self.has<GroundPath>() &&
            (!ordered || !floats || std::abs(goal.nextY - position.y) < 0.5)) {
            goals.remove(self);
            return;
        }
        const bool onGround = self.has<OnGround>();
        const double step = pace.speed * (onGround || flies || inWater ? 0.45 : 0.08);
        velocity.x += dx / std::max(distance, 0.01) * step * 0.35;
        velocity.z += dz / std::max(distance, 0.01) * step * 0.35;
        const double speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
        if (speed > step && speed > 0) {
            velocity.x *= step / speed;
            velocity.z *= step / speed;
        }
        if (!flies && !swims && onGround && goal.nextY > position.y + 0.4) {
            velocity.y = 0.42;
        }
        if (floats) {
            velocity.y += std::clamp((goal.y - position.y) * 0.02, -0.05, 0.05);
        }
        const float wanted = static_cast<float>(std::atan2(-dx, dz) * 180.0 / std::numbers::pi);
        const float turn = std::fmod(wanted - rotation.yaw + 540.0f, 360.0f) - 180.0f;
        rotation.yaw += std::clamp(turn, -30.0f, 30.0f);
        if (!chases) {
            rotation.headYaw = rotation.yaw;
        }
    }

    // A mob on foot stops in front of a deep drop and of lava, unless it is after somebody.
    inline void avoidDrop(Self<Read<Goal>, Read<Position>, ReadWrite<Velocity>, Has<Creature, OnGround>,
                               Without<Target, Flies, InWater>, Maybe<Swims, MoveOrder>>
                              self,
                          Change<Goal> goals, Shared<Level> level) {
        const auto [goal, position, velocity] = *self;
        if (self.has<Swims>() && !self.has<MoveOrder>()) {
            return;
        }
        const double dx = goal.nextX - position.x, dz = goal.nextZ - position.z;
        const double distance = std::max(std::sqrt(dx * dx + dz * dz), 0.01);
        const auto ahead = blockAt(position.x + dx / distance, position.y, position.z + dz / distance);
        const auto solid = [&](double down) {
            return level->solid(ahead.x + 0.5, ahead.y - down, ahead.z + 0.5);
        };
        const auto lava = [&](int y) {
            return BlockRegistry::Instance().Name(level->block(ahead.x, y, ahead.z)).contains("lava");
        };
        if ((!solid(0.5) && !solid(1.5) && !solid(2.5)) || lava(ahead.y) || lava(ahead.y - 1)) {
            goals.remove(self);
            velocity.x = velocity.z = 0;
        }
    }
}
