#include "client/systems/player/system/bedrock/decision/GlideBoostSystem.hpp"

namespace perlin::movement {
    namespace {
        constexpr int32_t kTicks = 20;
    }

    void boostGlide(Query<Read<InputTick>, Has<GlideBoostRequest, Simulated>> gliders,
                    Change<GlideBoostRequest> requests, Change<StartingEffects> effects) {
        effects.clear();
        for (const auto [actor, tick] : gliders.each()) {
            const auto boost = static_cast<int32_t>(physics::bds::MovementEffectType::GlideBoost);
            effects.put(actor, {{{tick.value, kTicks, boost}}});
        }
        requests.clear();
    }
}
