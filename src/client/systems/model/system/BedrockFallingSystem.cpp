#include "client/systems/model/system/BedrockFallingSystem.hpp"

#include "client/systems/model/system/FallingMotion.hpp"

#include <algorithm>

namespace perlin::entity {
    namespace {
        bool terrainReady(const Actor& e, const Falling& falling, const motion::Terrain& terrain) {
            const double half = fallingHalfWidth(e);
            const auto corrected = e.pos + falling.correction * 0.5;
            return terrain.Ready(e.pos, corrected, half) && terrain.Ready(corrected, corrected + e.vel, half);
        }
    }

    void fallBedrock(Query<ReadWrite<Actor>, ReadWrite<Falling>, Without<Collected>> actors,
                     Shared<BlockCollision> blocks) {
        for (const auto [handle, e, falling] : actors.each()) {
            falling.ticksSinceServer = std::min(falling.ticksSinceServer + 1, 1000000);
            if (!blocks->hits || !terrainReady(e, falling, blocks->terrain)) {
                holdAtServer(e, falling, *blocks);
                continue;
            }
            if (!liftOutOfBlocks(e, falling, *blocks)) {
                continue;
            }
            glm::dvec3 pos = pullToServer(e, falling, *blocks);
            if (falling.serverGrounded) {
                e.vel.y = 0.0;
            } else if (falling.tnt) {
                e.vel.y = static_cast<float>(e.vel.y) - tntGravity;
            } else {
                e.vel.y = (e.vel.y - 0.04) * 0.98;
            }
            const bool grounded = moveThroughBlocks(e, falling, *blocks, pos);
            if (falling.tnt) {
                glm::vec3 velocity = glm::vec3(e.vel) * tntDrag;
                if (grounded) {
                    velocity *= glm::vec3(0.7f, -0.5f, 0.7f);
                }
                e.vel = velocity;
            }
            settle(e, pos, grounded);
        }
    }
}
