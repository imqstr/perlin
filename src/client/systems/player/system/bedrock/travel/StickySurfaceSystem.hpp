#pragma once
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void slowOnStickySurface(Query<ReadWrite<physics::State>, Has<Travelling>,
                                   Without<FlightTravel, HeldByTeleport>, Maybe<Flying, SneakInput>>
                                 actors,
                             Shared<Terrain> terrain);
}
