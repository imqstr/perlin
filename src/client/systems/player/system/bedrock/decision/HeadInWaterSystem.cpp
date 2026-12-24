#include "client/systems/player/system/bedrock/decision/HeadInWaterSystem.hpp"

#include <bit>
#include <cmath>

namespace perlin::movement {
    namespace {
        bool underWater(const physics::State& state, float eyeHeight, const physics::World& blocks) {
            const float eyeY = static_cast<float>(state.y) + eyeHeight;
            const int y = static_cast<int>(std::floor(eyeY));
            const auto cell =
                blocks.Query(static_cast<int>(std::floor(state.x)), y, static_cast<int>(std::floor(state.z)));
            if (cell.fluid != 1) {
                return false;
            }
            const int depth = cell.fluidDepth < 8 ? cell.fluidDepth + 1 : 1;
            const float drop = static_cast<float>(depth) / 9.0f + std::bit_cast<float>(0xbde38e39u);
            const float surface = static_cast<float>(y + 1) - drop;
            return surface > eyeY;
        }
    }

    void senseHeadInWater(Query<Read<physics::State>, Maybe<Crawling, Gliding, Sneaking, Swimming>> actors,
                          Shared<Terrain> terrain, Change<HeadInWater> headInWater) {
        for (const auto [actor, state] : actors.each()) {
            const double eye = actors.hasAny<Crawling, Gliding, Swimming>(actor) ? physics::kCrawlEye
                               : actors.has<Sneaking>(actor)                     ? physics::kSneakEye
                                                                                 : physics::kStandEye;
            headInWater.set(actor, underWater(state, static_cast<float>(eye), *terrain->blocks));
        }
    }
}
