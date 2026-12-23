#pragma once
#include "client/systems/player/component/JavaTerrain.hpp"
#include "client/systems/player/component/JavaVehicle.hpp"
#include "client/systems/player/component/MovingBlocks.hpp"
#include "client/systems/player/component/Spectator.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void pushByPistons(Query<ReadWrite<physics::State>, Without<JavaVehicle, Spectator>> actors,
                       Shared<JavaTerrain> terrain, Shared<MovingBlocks> moving);
}
