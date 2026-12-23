#include "client/systems/model/system/JavaFallingSystem.hpp"

#include "client/systems/model/system/FallingMotion.hpp"

#include <algorithm>

namespace perlin::entity {
    void fallJava(Query<ReadWrite<Actor>, ReadWrite<Falling>, Without<Collected>> actors,
                  Shared<BlockCollision> blocks) {
        for (const auto [handle, e, falling] : actors.each()) {
            falling.ticksSinceServer = std::min(falling.ticksSinceServer + 1, 1000000);
            if (!blocks->hits) {
                holdAtServer(e, falling, *blocks);
                continue;
            }
            if (e.vel.y <= 0.0 && !liftOutOfBlocks(e, falling, *blocks)) {
                continue;
            }
            glm::dvec3 pos = pullToServer(e, falling, *blocks);
            if (falling.serverGrounded) {
                e.vel.y = 0.0;
            } else {
                e.vel.y = falling.tnt ? e.vel.y - 0.04 : (e.vel.y - 0.04) * 0.98;
            }
            const bool grounded = moveThroughBlocks(e, falling, *blocks, pos);
            if (falling.tnt) {
                e.vel *= 0.98;
                if (grounded) {
                    e.vel.x *= 0.7;
                    e.vel.z *= 0.7;
                }
            }
            settle(e, pos, grounded);
        }
    }
}
