#pragma once
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "util/Ecs.hpp"
#include "world/movement/MovementEffects.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void dragInWater(Query<ReadWrite<physics::State>, Read<physics::Attributes>, Has<WaterTravel>,
                           Maybe<Gliding, Sprinting, Swimming, physics::bds::MovementEffects>>
                         actors);
    void dragInLava(Query<ReadWrite<physics::State>, Has<LavaTravel>> actors);
}
