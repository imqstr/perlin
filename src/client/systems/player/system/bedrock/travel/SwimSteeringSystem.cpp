#include "client/systems/player/system/bedrock/travel/SwimSteeringSystem.hpp"

namespace perlin::movement {
    void steerSwimming(Query<ReadWrite<physics::State>, Read<LookHeight>, Read<JumpInput>,
                             Has<Swimming, Travelling>, Without<Gliding, WasFlying>, Maybe<HeadInWater>>
                           swimmers) {
        for (const auto [actor, state, look, jump] : swimmers.each()) {
            if (!state.inWater || jump.held) {
                continue;
            }
            const float gain = look.y < -0.2f ? 0.085f : 0.06f;
            const auto vy = static_cast<float>(state.vy);
            state.vy = look.y <= 0.0f || swimmers.has<HeadInWater>(actor) ? vy + (look.y - vy) * gain : 0.0f;
        }
    }

    void sinkInWater(
        Query<ReadWrite<physics::State>, Read<SneakInput>, Has<WaterTravel>, Without<Flying>> actors) {
        for (const auto [actor, state, sneak] : actors.each()) {
            if (sneak.held) {
                state.vy = static_cast<float>(state.vy) - 0.04f;
            }
        }
    }
}
