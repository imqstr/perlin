#pragma once
#include "client/systems/player/component/GlideBoostRequest.hpp"
#include "client/systems/player/component/InputTick.hpp"
#include "client/systems/player/component/Simulated.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void
    boostGlide(Query<Read<InputTick>, ReadWrite<physics::Input>, Has<GlideBoostRequest, Simulated>> gliders,
               Change<GlideBoostRequest> requests);
}
