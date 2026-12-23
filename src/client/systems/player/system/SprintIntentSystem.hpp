#pragma once
#include "client/systems/player/component/Blind.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/ForwardPush.hpp"
#include "client/systems/player/component/Hungry.hpp"
#include "client/systems/player/component/ItemUseSlowdown.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "client/systems/player/component/SneakInput.hpp"
#include "client/systems/player/component/SprintInput.hpp"
#include "client/systems/player/component/SprintRequest.hpp"
#include "client/systems/player/component/SprintTap.hpp"
#include "client/systems/player/component/SprintWish.hpp"
#include "client/systems/player/component/Sprinting.hpp"
#include "client/systems/player/component/SprintsByKey.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/component/TouchInput.hpp"
#include "client/systems/player/component/TouchesWater.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestSprinting(Query<Read<physics::State>, Read<physics::MoveVector>, Read<ForwardPush>,
                                Read<JumpInput>, Read<SneakInput>, Read<SprintInput>,
                                Maybe<Blind, Flying, Hungry, ItemUseSlowdown, SprintTap, Sprinting,
                                      SprintsByKey, Swimming, TouchInput, TouchesWater>>
                              actors,
                          Change<SprintTap> taps, Change<SprintsByKey> byKey, Change<SprintWish> wishes,
                          Change<SprintRequest> requests);
}
