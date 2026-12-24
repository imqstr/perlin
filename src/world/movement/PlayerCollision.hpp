#pragma once
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/Collision.hpp"
#include "world/movement/PhysicsNumerics.hpp"
#include <cstdint>
#include <vector>

namespace perlin::physics::collision {
    // The boxes that a move may touch.
    struct Obstacles {
        std::vector<bds::CollisionBox> boxes;
        std::vector<uint8_t> surfaces;
        bool preserveHorizontalMotion = false;
        // Where they were collected.
        bds::CollisionBox region{};
        // The move, cut to the longest that is allowed in one tick.
        bds::CollisionVector movement{};
    };

    // How the body stands on scaffolding and powder snow.
    struct Stance {
        bool fallThrough = false;
        float fallDistance = 0;
        bool canStandOnSnow = false;
    };

    bds::CollisionBox CollisionBox(const Box& box);
    Box PhysicsBox(const bds::CollisionBox& box);
    bool NoCollision(const World& world, const Box& box, std::vector<Box>& scratch);
    // Boxes that are known already stay, and the world adds what lies outside of their region.
    Obstacles FindObstacles(const World& world, const Box& start, bds::Float3 movement, float stepHeight,
                            Stance stance = {}, const Obstacles* known = nullptr);
    // Moves up or down first, then along x and z.
    bds::CollisionMove Sweep(const bds::CollisionBox& start, const bds::CollisionVector& movement,
                             const std::vector<bds::CollisionBox>& boxes,
                             bds::CollisionVector recoveryLimits);
}
