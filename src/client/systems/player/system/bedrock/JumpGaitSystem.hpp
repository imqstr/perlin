#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/JumpGait.hpp"
#include "client/systems/player/component/bedrock/JumpStarted.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/shared/PreviousState.hpp"
#include "client/systems/player/component/bedrock/Teleported.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void updateJumpGait(Query<Read<physics::State>, Read<PreviousState>,
                              Maybe<Flying, Gliding, JumpStarted, Passenger, Teleported>>
                            actors,
                        Change<JumpGait> gaits, Change<JumpStarted> jumps);
}
