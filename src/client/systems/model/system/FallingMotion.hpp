#pragma once
#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Falling.hpp"

namespace perlin::entity {
    inline constexpr float tntGravity = 0.04f, tntDrag = 0.98f;

    double fallingHalfWidth(const Actor& e);
    void holdAtServer(Actor& e, Falling& falling, const BlockCollision& blocks);
    glm::dvec3 pullToServer(const Actor& e, Falling& falling, const BlockCollision& blocks);
    // Moves the position by the velocity and returns whether the actor landed.
    bool moveThroughBlocks(Actor& e, Falling& falling, const BlockCollision& blocks, glm::dvec3& pos);
    void settle(Actor& e, const glm::dvec3& pos, bool grounded);

    void receiveFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround);
    void placeFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround);
    // False while the TNT has no free position to stand on.
    bool liftOutOfBlocks(Actor& e, Falling& falling, const BlockCollision& blocks);
}
