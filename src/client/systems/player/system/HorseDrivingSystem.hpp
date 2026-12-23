#pragma once
#include "client/systems/player/component/RidingHorse.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/component/VehicleMoved.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void driveHorses(Query<ReadWrite<RidingHorse>> riders, Shared<Terrain> terrain,
                     Change<VehicleMoved> moved);
}
