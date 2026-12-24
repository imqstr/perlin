#include "client/systems/player/system/bedrock/travel/GlideTravelSystem.hpp"

#include "world/movement/Gliding.hpp"

namespace perlin::movement {
    namespace bds = physics::bds;

    void liftGliders(Query<ReadWrite<physics::State>, Read<Gliding>, Has<Travelling>> gliders) {
        for (const auto [actor, state, gliding] : gliders.each()) {
            if (gliding.lifting) {
                const auto velocity = physics::VelocityOf(state);
                physics::SetVelocity(state, {velocity.x + 0.0f, velocity.y + 0.1f, velocity.z + 0.0f});
            }
        }
    }

    void glide(Query<ReadWrite<physics::State>, Read<Look>, Read<LastRotation>, Read<StatusEffects>,
                     Read<physics::bds::MovementEffects>, Has<GlideTravel>>
                   gliders) {
        constexpr auto kBoost = static_cast<int32_t>(bds::MovementEffectType::GlideBoost);
        for (const auto [actor, state, look, last, status, effects] : gliders.each()) {
            physics::SetVelocity(state, bds::GlideVelocity(physics::VelocityOf(state), last.rotation,
                                                           {-look.pitch, state.yaw}, status.slowFalling,
                                                           effects[kBoost].type != -1, state.fallDistance));
        }
    }
}
