#pragma once
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Immobile.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    // Rounds the state like the game, which has no doubles.
    void startTravel(Query<ReadWrite<physics::State>, Has<Simulated>, Maybe<Immobile>> actors,
                     Change<Travelling> travelling);
    void waitForTerrain(Query<ReadWrite<physics::State>, Without<Simulated>> actors);
}
