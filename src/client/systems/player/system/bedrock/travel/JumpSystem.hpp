#pragma once
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/JumpDelay.hpp"
#include "client/systems/player/component/bedrock/JumpRequest.hpp"
#include "client/systems/player/component/bedrock/JumpStarted.hpp"
#include "client/systems/player/component/bedrock/MovementScale.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/StatusEffects.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void swimUp(Query<ReadWrite<physics::State>, Read<JumpRequest>> actors);
    void climbScaffolding(
        Query<ReadWrite<physics::State>, Read<JumpRequest>, Maybe<Flying, HeldByTeleport, JumpDelay>> actors,
        Change<JumpDelay> delays, Change<JumpStarted> started);
    void jumpFromGround(
        Query<ReadWrite<physics::State>, Read<JumpRequest>, Read<physics::Attributes>, Read<StatusEffects>,
              Maybe<Flying, ForcedSneak, MovementScale, SneakInput, Sprinting>>
            actors,
        Shared<Terrain> terrain, Change<JumpDelay> delays, Change<JumpStarted> started);
}
