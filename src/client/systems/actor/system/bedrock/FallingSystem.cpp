#include "client/systems/actor/system/bedrock/FallingSystem.hpp"

#include "client/systems/actor/system/shared/FallingMotion.hpp"

#include <algorithm>

namespace perlin::entity {
    namespace {
        bool terrainReady(const glm::dvec3& pos, const glm::dvec3& velocity, const CollisionBox* box,
                          const Falling& falling, const motion::Terrain& terrain) {
            const double half = fallingHalfWidth(box);
            const auto corrected = pos + falling.correction * 0.5;
            return terrain.Ready(pos, corrected, half) &&
                   terrain.Ready(corrected, corrected + velocity, half);
        }
    }

    void fallBedrock(Query<ReadWrite<Transform>, ReadWrite<PreviousTransform>, ReadWrite<Velocity>,
                           ReadWrite<MoveSerial>, ReadWrite<Falling>, Without<Collected>, Maybe<CollisionBox>>
                         actors,
                     Change<OnGround> ground, Shared<BlockCollision> blocks) {
        for (const auto [actor, transform, previous, velocity, moves, falling] : actors.each()) {
            const auto* box = actors.find<CollisionBox>(actor);
            falling.ticksSinceServer = std::min(falling.ticksSinceServer + 1, 1000000);
            if (!blocks->hits || !terrainReady(transform.pos, velocity.vel, box, falling, blocks->terrain)) {
                holdAtServer(transform, previous, falling, *blocks);
                continue;
            }
            if (!liftOutOfBlocks(transform, previous, velocity, box, falling, *blocks)) {
                continue;
            }
            glm::dvec3 pos = pullToServer(transform.pos, box, falling, *blocks);
            if (falling.serverGrounded) {
                velocity.vel.y = 0.0;
            } else if (falling.tnt) {
                velocity.vel.y = static_cast<float>(velocity.vel.y) - tntGravity;
            } else {
                velocity.vel.y = (velocity.vel.y - 0.04) * 0.98;
            }
            const bool grounded = moveThroughBlocks(pos, velocity, box, falling, *blocks);
            if (falling.tnt) {
                glm::vec3 slowed = glm::vec3(velocity.vel) * tntDrag;
                if (grounded) {
                    slowed *= glm::vec3(0.7f, -0.5f, 0.7f);
                }
                velocity.vel = slowed;
            }
            settle(transform, moves, pos);
            ground.set(actor, grounded);
        }
    }
}
