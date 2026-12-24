#include "client/systems/player/system/bedrock/decision/HeadInWaterSystem.hpp"

#include "world/movement/FluidState.hpp"
#include "world/movement/PlayerCollision.hpp"

#include <bit>
#include <cmath>

namespace perlin::movement {
    namespace {
        // Water in the same place as another block does not count.
        BreathBlock breathes(const physics::BlockShape& block) {
            if (block.fluid != 0) {
                return BreathBlock::Liquid;
            }
            return block.isAir && block.Empty() ? BreathBlock::Air : BreathBlock::Other;
        }

        bool wades(const physics::State& state, const physics::World& blocks) {
            const bool low = state.collisionHeight == static_cast<float>(physics::kSneakHeight);
            const auto body = physics::collision::CollisionBox(physics::BoundingBox(state, low));
            return physics::TouchesFluid(
                blocks, physics::collision::PhysicsBox(physics::bds::MakeLiquidQueryBounds(body).water),
                physics::kWaterMaterial);
        }

        bool covers(const physics::BlockShape& cell, int y, float eyeY) {
            if (cell.fluid != 1) {
                return false;
            }
            const int depth = cell.fluidDepth < 8 ? cell.fluidDepth + 1 : 1;
            const float drop = static_cast<float>(depth) / 9.0f + std::bit_cast<float>(0xbde38e39u);
            const float surface = static_cast<float>(y + 1) - drop;
            return surface > eyeY;
        }
    }

    void senseHeadInWater(Query<Read<physics::State>, Read<EyeLevel>> actors, Shared<Terrain> terrain,
                          Change<HeadInWater> headInWater, Change<BreathBlock> breath) {
        const auto& blocks = *terrain->blocks;
        for (const auto [actor, state, eyes] : actors.each()) {
            const float eyeY =
                (static_cast<float>(state.y) + static_cast<float>(physics::kStandEye)) - eyes.Drop(0.0f);
            const int x = static_cast<int>(std::floor(state.x)), y = static_cast<int>(std::floor(eyeY)),
                      z = static_cast<int>(std::floor(state.z));
            headInWater.set(actor, covers(blocks.Query(x, y, z), y, eyeY) && wades(state, blocks));
            breath.put(actor, breathes(blocks.CollisionQuery(x, y, z)));
        }
    }
}
