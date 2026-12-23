#pragma once
#include "client/systems/player/component/RiderInput.hpp"
#include "client/systems/player/vehicle/component/JumpCharge.hpp"
#include "client/systems/player/vehicle/component/PendingJump.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void chargeHorseJumps(Query<ReadWrite<JumpCharge>, Read<RiderInput>> horses, Change<PendingJump> jumps);
}
