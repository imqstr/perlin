#include "client/systems/player/system/bedrock/travel/InsideBlockSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/InsideQuery.hpp"
#include "world/movement/PlayerCollision.hpp"

#include <utility>

namespace perlin::movement {
    namespace bds = physics::bds;

    void senseInsideBlocks(
        Query<Read<physics::State>, Has<Travelling>, Maybe<Flying, ForcedSneak, SneakInput>> actors,
        Shared<Terrain> terrain, Change<InsideBlocks> insides) {
        const auto& blocks = *terrain->blocks;
        for (const auto [actor, state] : actors.each()) {
            InsideBlocks inside;
            bds::CollectInsideCells(
                physics::collision::CollisionBox(physics::BoundingBox(state, crouches(actors, actor))), 0.0f,
                true,
                [&](const bds::CollisionBox& region) {
                    return blocks.InsideRegionReady(region);
                },
                [&](int32_t x, int32_t y, int32_t z) {
                    const auto shape = blocks.Query(x, y, z);
                    inside.web |= shape.web;
                    inside.powderSnow |= shape.powderSnow;
                    inside.berryBush |= shape.berryBush;
                    if (shape.bubbleColumn) {
                        const auto above = blocks.Query(x, y + 1, z);
                        inside.bubbles.push_back({.down = shape.bubbleColumn < 0,
                                                  .surface = above.isAir && !above.fluid && above.Empty()});
                    }
                    if (shape.honey) {
                        inside.honey.push_back({x, y, z});
                    }
                });
            if (!inside.empty()) {
                insides.put(actor, std::move(inside));
            }
        }
    }
}
