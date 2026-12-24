#pragma once
#include "client/systems/player/component/bedrock/GlideBoostRequest.hpp"
#include "client/systems/player/component/bedrock/InputTick.hpp"
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void
    boostGlide(Query<Read<InputTick>, ReadWrite<physics::Input>, Has<GlideBoostRequest, Simulated>> gliders,
               Change<GlideBoostRequest> requests);
}
