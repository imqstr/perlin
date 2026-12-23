#pragma once
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Sprinting.hpp"
#include "network/java/JavaMovement.hpp"
#include "util/Ecs.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void settleControls(
        Query<ReadWrite<physics::java189::Controls>, Read<java::MovementAttribute>, Maybe<Flying, Sprinting>>
            actors);
}
