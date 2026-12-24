#include "client/systems/player/system/bedrock/travel/SwimSteeringSystem.hpp"

namespace perlin::movement {
    void sinkInWater(
        Query<ReadWrite<physics::State>, Read<SneakInput>, Has<Travelling>, Without<WasFlying>> actors) {
        for (const auto [actor, state, sneak] : actors.each()) {
            if (sneak.held && state.inWater) {
                state.vy = static_cast<float>(state.vy) - 0.04f;
            }
        }
    }

    void steerSwimming(Query<ReadWrite<physics::State>, Read<LookHeight>, Has<Swimming, Travelling>,
                             Without<Gliding, Jumping>, Maybe<BreathBlock, WasFlying>>
                           swimmers) {
        for (const auto [actor, state, look] : swimmers.each()) {
            if (!state.inWater) {
                continue;
            }
            const bool flies = swimmers.has<WasFlying>(actor);
            const auto* breath = swimmers.find<BreathBlock>(actor);
            const bool submerged =
                breath && (*breath == BreathBlock::Liquid || (flies && *breath == BreathBlock::Other));
            const float gain = flies ? 1.3f : look.y < -0.2f ? 0.085f : 0.06f;
            const auto vy = static_cast<float>(state.vy);
            state.vy = look.y <= 0.0f || submerged ? vy + (look.y - vy) * gain : 0.0f;
        }
    }
}
