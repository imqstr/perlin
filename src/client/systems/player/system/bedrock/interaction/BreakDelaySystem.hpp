#pragma once
#include "client/systems/player/component/bedrock/interaction/AttackInput.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakClock.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakDelay.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void ageBreakDelay(Query<Read<AttackInput>, ReadWrite<BreakClock>, ReadWrite<BreakDelay>> waiting,
                       Change<BreakDelay> delays);
}
