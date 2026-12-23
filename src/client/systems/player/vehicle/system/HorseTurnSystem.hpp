#pragma once
#include "client/systems/player/component/RiderInput.hpp"
#include "client/systems/player/vehicle/component/Horse.hpp"
#include "client/systems/player/vehicle/component/Rotation.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void turnHorses(Query<ReadWrite<Rotation>, Read<RiderInput>, Has<Horse>> horses);
}
