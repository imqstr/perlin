#pragma once
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/MovingBlocks.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/Vehicle.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void pushByPistons(Query<ReadWrite<physics::State>, Without<JavaVehicle, Spectator>> actors,
                       Shared<JavaTerrain> terrain, Shared<MovingBlocks> moving);
}
