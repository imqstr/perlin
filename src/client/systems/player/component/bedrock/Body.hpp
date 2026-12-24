#pragma once
#include "client/systems/player/EyeLevel.hpp"
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/JumpDelay.hpp"
#include "client/systems/player/component/bedrock/LastRotation.hpp"
#include "client/systems/player/component/bedrock/MoveAttempt.hpp"
#include "client/systems/player/component/bedrock/Snapshot.hpp"
#include "client/systems/player/component/bedrock/SpinAttack.hpp"
#include "client/systems/player/component/bedrock/StuckInBlock.hpp"
#include "client/systems/player/component/bedrock/SwimAmount.hpp"
#include "world/movement/Collision.hpp"
#include "world/movement/MovementEffects.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    // What one tick of movement hands on to the next.
    using Body =
        Snapshot<physics::State, physics::bds::MovementEffects, physics::bds::RecoveryState, SwimAmount,
                 EyeLevel, LastRotation, JumpDelay, StuckInBlock, SpinAttack, MoveAttempt, HeldByTeleport>;

    inline void resetBody(entt::registry& actors, entt::entity actor) {
        actors.remove<JumpDelay, StuckInBlock, SpinAttack, MoveAttempt, HeldByTeleport>(actor);
        actors.emplace_or_replace<physics::State>(actor);
        actors.emplace_or_replace<physics::bds::MovementEffects>(actor);
        actors.emplace_or_replace<physics::bds::RecoveryState>(actor);
        actors.emplace_or_replace<SwimAmount>(actor);
        actors.emplace_or_replace<EyeLevel>(actor);
        actors.emplace_or_replace<LastRotation>(actor);
    }
}
