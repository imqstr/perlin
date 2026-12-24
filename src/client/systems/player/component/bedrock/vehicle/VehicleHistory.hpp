#pragma once
#include "client/systems/player/component/bedrock/vehicle/RiderInput.hpp"
#include "client/systems/player/component/shared/TickHistory.hpp"
#include "client/systems/player/component/bedrock/vehicle/AngularVelocity.hpp"
#include "client/systems/player/component/bedrock/vehicle/BoatPaddles.hpp"
#include "client/systems/player/component/bedrock/vehicle/HorseTraits.hpp"
#include "client/systems/player/component/bedrock/vehicle/JumpCharge.hpp"
#include "client/systems/player/component/bedrock/MoveAttempt.hpp"
#include "client/systems/player/component/bedrock/vehicle/Leashed.hpp"
#include "client/systems/player/component/bedrock/vehicle/OnGround.hpp"
#include "client/systems/player/component/bedrock/vehicle/PendingJump.hpp"
#include "client/systems/player/component/bedrock/vehicle/Position.hpp"
#include "client/systems/player/component/bedrock/vehicle/Rotation.hpp"
#include "client/systems/player/component/bedrock/Snapshot.hpp"
#include "client/systems/player/component/bedrock/StepsUpOnce.hpp"
#include "client/systems/player/component/bedrock/StuckInBlock.hpp"
#include "client/systems/player/component/bedrock/vehicle/Submersion.hpp"
#include "client/systems/player/component/bedrock/vehicle/Velocity.hpp"
#include "client/systems/player/component/bedrock/vehicle/WaveClock.hpp"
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
