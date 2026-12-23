#pragma once
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/JumpGait.hpp"
#include "client/systems/player/component/JumpStarted.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/PreviousState.hpp"
#include "client/systems/player/component/Teleported.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void updateJumpGait(Query<Read<physics::State>, Read<PreviousState>,
                              Maybe<Flying, Gliding, JumpStarted, Passenger, Teleported>>
                            actors,
                        Change<JumpGait> gaits, Change<JumpStarted> jumps);
}
