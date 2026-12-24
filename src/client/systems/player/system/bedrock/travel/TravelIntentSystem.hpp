#pragma once
#include "client/systems/player/component/bedrock/TravelIntent.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void intendTravel(Query<Read<physics::MoveVector>, Has<Travelling>> actors, Change<TravelIntent> intents);
}
