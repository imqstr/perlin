#pragma once
#include "client/systems/player/component/bedrock/LastRotation.hpp"
#include "client/systems/player/component/bedrock/Look.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/StatusEffects.hpp"
#include "util/Ecs.hpp"
#include "world/movement/MovementEffects.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    // In creative mode, holding the jump key lifts the glider.
    void liftGliders(Query<ReadWrite<physics::State>, Read<Gliding>, Has<Travelling>> gliders);
    void glide(Query<ReadWrite<physics::State>, Read<Look>, Read<LastRotation>, Read<StatusEffects>,
                     Read<physics::bds::MovementEffects>, Has<GlideTravel>>
                   gliders);
}
