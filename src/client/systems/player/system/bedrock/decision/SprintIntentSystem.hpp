#pragma once
#include "client/systems/player/component/shared/Blind.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/ForwardPush.hpp"
#include "client/systems/player/component/shared/Hungry.hpp"
#include "client/systems/player/component/bedrock/ItemUseSlowdown.hpp"
#include "client/systems/player/component/bedrock/Jumping.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/SprintInput.hpp"
#include "client/systems/player/component/bedrock/MoveAttempt.hpp"
#include "client/systems/player/component/bedrock/SprintReleased.hpp"
#include "client/systems/player/component/bedrock/SprintRequest.hpp"
#include "client/systems/player/component/shared/SprintTap.hpp"
#include "client/systems/player/component/bedrock/SprintWish.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/bedrock/SprintsByKey.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/TouchInput.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestSprinting(Query<Read<physics::State>, Read<physics::MoveVector>, Read<ForwardPush>,
                                Read<SneakInput>, Read<SprintInput>,
                                Maybe<Blind, Flying, Hungry, ItemUseSlowdown, Jumping, MoveAttempt, SprintTap,
                                      Sprinting, SprintsByKey, Swimming, TouchInput, TouchesWater>>
                              actors,
                          Change<SprintTap> taps, Change<SprintsByKey> byKey, Change<SprintWish> wishes,
                          Change<SprintReleased> releases, Change<SprintRequest> requests);
}
