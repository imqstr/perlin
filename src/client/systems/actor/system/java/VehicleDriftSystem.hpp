#pragma once
#include "client/systems/actor/component/java/ServerVehicle.hpp"
#include "client/systems/actor/component/shared/Interpolation.hpp"
#include "client/systems/actor/component/shared/OnGround.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "client/systems/actor/component/shared/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    // Runs before `interpolate`: a boat does not drift in the tick in which it arrives.
    void driftVehicles(Query<ReadWrite<Transform>, ReadWrite<Velocity>, Read<ServerVehicle>,
                             Without<Interpolation>, Maybe<OnGround>>
                           vehicles);
}
