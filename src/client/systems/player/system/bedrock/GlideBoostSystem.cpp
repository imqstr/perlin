#include "client/systems/player/system/bedrock/GlideBoostSystem.hpp"
#include "world/movement/MovementEffects.hpp"

namespace perlin::movement {
    namespace {
        constexpr int32_t kTicks = 20;
    }

    void
    boostGlide(Query<Read<InputTick>, ReadWrite<physics::Input>, Has<GlideBoostRequest, Simulated>> gliders,
               Change<GlideBoostRequest> requests) {
        for (const auto [actor, tick, input] : gliders.each()) {
            input.movementEffects.push_back(
                {tick.value, kTicks, static_cast<int32_t>(physics::bds::MovementEffectType::GlideBoost)});
        }
        requests.clear();
    }
}
