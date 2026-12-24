#pragma once
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/JumpDelay.hpp"
#include "client/systems/player/component/bedrock/Jumping.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    // Letting go of the key ends the delay.
    void resetJumpDelay(Query<Has<Travelling>, Without<Jumping>> actors, Change<JumpDelay> delays);
    void ageJumpDelay(Query<ReadWrite<JumpDelay>, Has<Travelling>, Without<HeldByTeleport, WasFlying>> actors,
                      Change<JumpDelay> delays);
}
