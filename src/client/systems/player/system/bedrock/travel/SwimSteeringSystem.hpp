#pragma once
#include "client/systems/player/component/bedrock/BreathBlock.hpp"
#include "client/systems/player/component/bedrock/Jumping.hpp"
#include "client/systems/player/component/bedrock/LookHeight.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    // A swimmer goes where they look, a flying one almost at once.
    void steerSwimming(Query<ReadWrite<physics::State>, Read<LookHeight>, Has<Swimming, Travelling>,
                             Without<Gliding, Jumping>, Maybe<BreathBlock, WasFlying>>
                           swimmers);
    void
    sinkInWater(Query<ReadWrite<physics::State>, Read<SneakInput>, Has<WaterTravel>, Without<Flying>> actors);
}
