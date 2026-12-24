#pragma once
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void touchFluids(Query<ReadWrite<physics::State>, Has<Travelling>> actors, Shared<Terrain> terrain);
}
