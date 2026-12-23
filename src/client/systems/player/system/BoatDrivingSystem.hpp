#pragma once
#include "client/systems/player/component/RidingBoat.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/component/VehicleMoved.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void driveBoats(Query<ReadWrite<RidingBoat>> riders, Shared<Terrain> terrain, Change<VehicleMoved> moved);
}
