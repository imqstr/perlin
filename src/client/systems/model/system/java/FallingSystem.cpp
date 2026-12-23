#include "client/systems/model/system/java/FallingSystem.hpp"

#include "client/systems/model/system/shared/FallingMotion.hpp"

#include <algorithm>

namespace perlin::entity {
    void fallJava(Query<ReadWrite<Transform>, ReadWrite<PreviousTransform>, ReadWrite<Velocity>,
                        ReadWrite<MoveSerial>, ReadWrite<Falling>, Without<Collected>, Maybe<CollisionBox>>
                      actors,
                  Change<OnGround> ground, Shared<BlockCollision> blocks) {
        for (const auto [actor, transform, previous, velocity, moves, falling] : actors.each()) {
            const auto* box = actors.find<CollisionBox>(actor);
            falling.ticksSinceServer = std::min(falling.ticksSinceServer + 1, 1000000);
            if (!blocks->hits) {
                holdAtServer(transform, previous, falling, *blocks);
                continue;
            }
            if (velocity.vel.y <= 0.0 &&
                !liftOutOfBlocks(transform, previous, velocity, box, falling, *blocks)) {
                continue;
            }
            glm::dvec3 pos = pullToServer(transform.pos, box, falling, *blocks);
            if (falling.serverGrounded) {
                velocity.vel.y = 0.0;
            } else {
                velocity.vel.y = falling.tnt ? velocity.vel.y - 0.04 : (velocity.vel.y - 0.04) * 0.98;
            }
            const bool grounded = moveThroughBlocks(pos, velocity, box, falling, *blocks);
            if (falling.tnt) {
                velocity.vel *= 0.98;
                if (grounded) {
                    velocity.vel.x *= 0.7;
                    velocity.vel.z *= 0.7;
                }
            }
            settle(transform, moves, pos);
            ground.set(actor, grounded);
        }
    }
}
