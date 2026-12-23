#pragma once
#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>

namespace perlin::entity {
    struct Actor;
    struct BlockCollision;
    struct Falling;

    void fall(entt::registry& world);
    void receiveFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround);
    void placeFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround);
    // False while the TNT has no free position to stand on.
    bool liftOutOfBlocks(Actor& e, Falling& falling, const BlockCollision& blocks);
}
