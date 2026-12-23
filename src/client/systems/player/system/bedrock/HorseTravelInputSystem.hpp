#pragma once
#include "client/systems/player/component/bedrock/RiderInput.hpp"
#include "client/systems/player/component/bedrock/HorseTraits.hpp"
#include "client/systems/player/component/bedrock/Rotation.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void prepareHorseTravel(
        Query<ReadWrite<physics::State>, ReadWrite<physics::Input>, ReadWrite<physics::Attributes>,
              Read<RiderInput>, Read<Rotation>, Read<HorseTraits>>
            horses);
}
