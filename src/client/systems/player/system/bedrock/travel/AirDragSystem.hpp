#pragma once
#include "client/systems/player/component/bedrock/ClimbsWall.hpp"
#include "client/systems/player/component/bedrock/Creative.hpp"
#include "client/systems/player/component/bedrock/Footing.hpp"
#include "client/systems/player/component/bedrock/NoClip.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/bedrock/Weightless.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    // Somebody who takes off brakes like a flyer already in the first tick.
    void dragInAir(Query<ReadWrite<physics::State>, Read<physics::Attributes>, Read<Footing>, Has<WalkTravel>,
                         Maybe<ClimbsWall, Creative, Flying, Weightless, physics::MoveVector>>
                       actors);
    void dragFlight(Query<ReadWrite<physics::State>, Read<physics::Attributes>, Read<Footing>,
                          Has<FlightTravel>, Maybe<Creative, Flying, NoClip, physics::MoveVector>>
                        flyers);
}
