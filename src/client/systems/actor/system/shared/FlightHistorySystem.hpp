#pragma once
#include "client/systems/actor/component/shared/Death.hpp"
#include "client/systems/actor/component/shared/FlightHistory.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void recordFlight(Query<Read<Transform>, ReadWrite<FlightHistory>, Without<Death>> dragons);
}
