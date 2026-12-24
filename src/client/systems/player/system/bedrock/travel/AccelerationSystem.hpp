#pragma once
#include "client/systems/player/component/bedrock/FlySpeed.hpp"
#include "client/systems/player/component/bedrock/Footing.hpp"
#include "client/systems/player/component/bedrock/TravelIntent.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "util/Ecs.hpp"
#include "world/movement/MovementEffects.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void accelerateInWater(Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<physics::Attributes>,
                                 Has<WaterTravel>, Maybe<Gliding, Swimming, physics::bds::MovementEffects>>
                               actors);
    void accelerateInLava(
        Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<physics::Attributes>, Has<LavaTravel>>
            actors);
    void accelerateWalking(Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<physics::Attributes>,
                                 Read<Footing>, Has<WalkTravel>, Maybe<Sprinting>>
                               actors);
    void accelerateFlight(Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<physics::Attributes>,
                                Read<FlySpeed>, Has<FlightTravel>, Maybe<Sprinting>>
                              flyers);
}
