#pragma once
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    // Pushing against a low bank lifts the actor out of the liquid.
    void climbOutOfLiquid(Query<ReadWrite<physics::State>, Read<MoveSweep>, Without<FlightTravel>,
                                Maybe<Flying, ForcedSneak, LavaTravel, SneakInput, WaterTravel>>
                              actors,
                          Shared<Terrain> terrain);
}
