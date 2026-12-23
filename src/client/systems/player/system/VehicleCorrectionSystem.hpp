#pragma once
#include "client/systems/multiplayer/session/VehicleCorrection.hpp"
#include "client/systems/player/component/RidingBoat.hpp"
#include "client/systems/player/component/RidingHorse.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/component/VehicleMoved.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void correctVehicles(Query<ReadWrite<RidingBoat>> boats, Query<ReadWrite<RidingHorse>> horses,
                         Shared<session::VehicleCorrection> server, Shared<Terrain> terrain,
                         Change<VehicleMoved> moved);
}
