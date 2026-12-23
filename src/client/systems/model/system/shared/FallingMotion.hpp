#pragma once
#include "client/systems/model/component/shared/BlockCollision.hpp"
#include "client/systems/model/component/shared/CollisionBox.hpp"
#include "client/systems/model/component/shared/Falling.hpp"
#include "client/systems/model/component/shared/MoveSerial.hpp"
#include "client/systems/model/component/shared/PreviousTransform.hpp"
#include "client/systems/model/component/shared/Transform.hpp"
#include "client/systems/model/component/shared/Velocity.hpp"

namespace perlin::entity {
    inline constexpr float tntGravity = 0.04f, tntDrag = 0.98f;

    double fallingHalfWidth(const CollisionBox* box);
    void holdAtServer(Transform& transform, PreviousTransform& previous, Falling& falling,
                      const BlockCollision& blocks);
    glm::dvec3 pullToServer(glm::dvec3 pos, const CollisionBox* box, Falling& falling,
                            const BlockCollision& blocks);
    // Moves the position by the velocity and returns whether the actor landed.
    bool moveThroughBlocks(glm::dvec3& pos, Velocity& velocity, const CollisionBox* box, Falling& falling,
                           const BlockCollision& blocks);
    void settle(Transform& transform, MoveSerial& moves, const glm::dvec3& pos);

    void receiveFalling(Transform& transform, PreviousTransform& previous, Velocity& velocity,
                        Falling& falling, const glm::dvec3& pos, bool onGround);
    void placeFalling(Velocity& velocity, Falling& falling, const glm::dvec3& pos, bool onGround);
    // False while the TNT has no free position to stand on.
    bool liftOutOfBlocks(Transform& transform, PreviousTransform& previous, Velocity& velocity,
                         const CollisionBox* box, Falling& falling, const BlockCollision& blocks);
}
