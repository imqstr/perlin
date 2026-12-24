#pragma once
#include "client/systems/player/component/bedrock/CameraSteering.hpp"
#include "client/systems/player/component/bedrock/Look.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void steerByCamera(
        Query<Read<CameraSteering>, ReadWrite<Look>, ReadWrite<physics::MoveVector>, Without<Passenger>>
            actors);
}
