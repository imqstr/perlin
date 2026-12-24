#pragma once
#include "client/systems/player/component/bedrock/BounceGravity.hpp"
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "client/systems/player/component/bedrock/Restitution.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void hitBlocks(Query<ReadWrite<physics::State>, Read<MoveSweep>,
                         Maybe<FlightTravel, Flying, Restitution, SneakInput>>
                       actors,
                   Change<Restitution> restitutions);
    void
    bounce(Query<ReadWrite<physics::State>, Read<Restitution>, Read<MoveSweep>, Maybe<FlightTravel>> actors,
           Change<Restitution> restitutions, Change<BounceGravity> gravities);
}
