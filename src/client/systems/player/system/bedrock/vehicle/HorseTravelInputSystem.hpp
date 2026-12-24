#pragma once
#include "client/systems/player/component/bedrock/vehicle/RiderInput.hpp"
#include "client/systems/player/component/bedrock/vehicle/HorseTraits.hpp"
#include "client/systems/player/component/bedrock/vehicle/Rotation.hpp"
#include "client/systems/player/component/bedrock/ClimbAbility.hpp"
#include "client/systems/player/component/bedrock/TravelIntent.hpp"
#include "client/systems/player/component/bedrock/Weightless.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void prepareHorseTravel(
        Query<ReadWrite<physics::State>, ReadWrite<TravelIntent>, ReadWrite<ClimbAbility>,
              ReadWrite<physics::Attributes>, Read<RiderInput>, Read<Rotation>, Read<HorseTraits>>
            horses,
        Change<Weightless> weightless);
}
