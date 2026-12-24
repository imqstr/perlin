#include "client/systems/player/system/bedrock/decision/HeadroomSystem.hpp"

namespace perlin::movement {
    namespace {
        Headroom tallestPose(const physics::State& state, const physics::World& blocks) {
            if (physics::PoseFits(state, blocks, physics::kStandHeight)) {
                return Headroom::Standing;
            }
            if (physics::PoseFits(state, blocks, physics::kSneakHeight)) {
                return Headroom::Sneaking;
            }
            return physics::PoseFits(state, blocks, physics::kCrawlHeight) ? Headroom::Crawling
                                                                           : Headroom::None;
        }
    }

    void senseHeadroom(Query<Read<physics::State>> actors, Shared<Terrain> terrain,
                       Change<Headroom> headroom) {
        for (const auto [actor, state] : actors.each()) {
            headroom.put(actor, tallestPose(state, *terrain->blocks));
        }
    }
}
