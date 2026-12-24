#pragma once
#include "client/systems/player/component/bedrock/ClimbAbility.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/JumpDelay.hpp"
#include "client/systems/player/component/bedrock/JumpRequest.hpp"
#include "client/systems/player/component/bedrock/Jumping.hpp"
#include "client/systems/player/component/bedrock/ScaffoldingContact.hpp"
#include "client/systems/player/component/bedrock/SwimAmount.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void holdJump(Query<Read<JumpInput>, Maybe<WasFlying>> actors, Change<Jumping> jumping);
    void
    triggerJump(Query<Read<physics::State>, Read<SwimAmount>, Read<ClimbAbility>, Has<Jumping, Travelling>,
                      Maybe<Flying, ForcedSneak, Gliding, HeadInWater, HeldByTeleport, JumpDelay,
                            ScaffoldingContact, SneakInput, Swimming>>
                    jumpers,
                Shared<Terrain> terrain, Change<JumpRequest> requests);
}
