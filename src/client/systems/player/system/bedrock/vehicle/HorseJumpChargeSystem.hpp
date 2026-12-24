#pragma once
#include "client/systems/player/component/bedrock/vehicle/RiderInput.hpp"
#include "client/systems/player/component/bedrock/vehicle/JumpCharge.hpp"
#include "client/systems/player/component/bedrock/vehicle/PendingJump.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void chargeHorseJumps(Query<ReadWrite<JumpCharge>, Read<RiderInput>> horses, Change<PendingJump> jumps);
}
