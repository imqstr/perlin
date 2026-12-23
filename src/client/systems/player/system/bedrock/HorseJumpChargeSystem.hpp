#pragma once
#include "client/systems/player/component/bedrock/RiderInput.hpp"
#include "client/systems/player/component/bedrock/JumpCharge.hpp"
#include "client/systems/player/component/bedrock/PendingJump.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void chargeHorseJumps(Query<ReadWrite<JumpCharge>, Read<RiderInput>> horses, Change<PendingJump> jumps);
}
