#pragma once
#include "client/systems/player/component/bedrock/RiderInput.hpp"
#include "client/systems/player/component/shared/TickHistory.hpp"
#include "client/systems/player/component/bedrock/AngularVelocity.hpp"
#include "client/systems/player/component/bedrock/BoatPaddles.hpp"
#include "client/systems/player/component/bedrock/HorseTraits.hpp"
#include "client/systems/player/component/bedrock/JumpCharge.hpp"
#include "client/systems/player/component/bedrock/MoveAttempt.hpp"
#include "client/systems/player/component/bedrock/Leashed.hpp"
#include "client/systems/player/component/bedrock/OnGround.hpp"
#include "client/systems/player/component/bedrock/PendingJump.hpp"
#include "client/systems/player/component/bedrock/Position.hpp"
#include "client/systems/player/component/bedrock/Rotation.hpp"
#include "client/systems/player/component/bedrock/Snapshot.hpp"
#include "client/systems/player/component/bedrock/StepsUpOnce.hpp"
#include "client/systems/player/component/bedrock/StuckInBlock.hpp"
#include "client/systems/player/component/bedrock/Submersion.hpp"
#include "client/systems/player/component/bedrock/Velocity.hpp"
#include "client/systems/player/component/bedrock/WaveClock.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <cstdint>

namespace perlin::movement::vehicle {
    // What a tick was given and what it left behind.
    template <class Given, class State> struct DrivenTick {
        uint64_t tick = 0;
        Given given;
        State after;
    };

    using BoatTick = DrivenTick<Snapshot<RiderInput, Leashed>,
                                Snapshot<Position, Velocity, Rotation, AngularVelocity, OnGround, BoatPaddles,
                                         Submersion, WaveClock, physics::bds::RecoveryState>>;
    using HorseTick =
        DrivenTick<Snapshot<RiderInput, HorseTraits>,
                   Snapshot<physics::State, physics::bds::RecoveryState, StuckInBlock, MoveAttempt,
                            StepsUpOnce, Rotation, JumpCharge, PendingJump, WaveClock>>;
}
