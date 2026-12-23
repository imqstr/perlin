#pragma once
#include "client/systems/player/component/bedrock/GlideBoostRequest.hpp"
#include "client/systems/player/component/bedrock/InputTick.hpp"
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "client/systems/player/component/bedrock/StartingEffects.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    // A rocket that was used this tick pushes the glider.
    void boostGlide(Query<Read<InputTick>, Has<GlideBoostRequest, Simulated>> gliders,
                    Change<GlideBoostRequest> requests, Change<StartingEffects> effects);
}
