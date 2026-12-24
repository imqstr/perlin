#include "client/systems/player/system/bedrock/travel/BubbleColumnSystem.hpp"

#include "world/movement/VerticalMotion.hpp"

namespace perlin::movement {
    void riseInBubbles(Query<ReadWrite<physics::State>, Read<InsideBlocks>, Without<WasFlying>> actors) {
        for (const auto [actor, state, inside] : actors.each()) {
            for (const auto [down, surface] : inside.bubbles) {
                state.vy = physics::bds::BubbleColumnVelocity(static_cast<float>(state.vy), down,
                                                              state.fallDistance, surface);
            }
        }
    }
}
