#pragma once
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/Look.hpp"
#include "client/systems/player/component/bedrock/NearbyMobs.hpp"
#include "client/systems/player/component/bedrock/RiptideRequest.hpp"
#include "client/systems/player/component/bedrock/SpinAttack.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void findSpinTargets(Query<Read<NearbyMobs>, Maybe<RiptideRequest, SpinAttack>> actors,
                         Change<SpinTargets> targets);
    void startSpinAttack(Query<ReadWrite<physics::State>, Read<RiptideRequest>, Read<Look>, Has<Travelling>,
                               Maybe<HeadInWater>>
                             actors,
                         Change<RiptideRequest> requests, Change<SpinAttack> spins,
                         Change<SpinStarted> started);
    // A spin bounces off mobs. It ends there, at a wall, on the ground or after a second.
    void endSpinAttack(
        Query<ReadWrite<physics::State>, ReadWrite<SpinAttack>, Has<Travelling>, Maybe<SpinTargets>> spinners,
        Change<SpinAttack> spins, Change<SpinEnded> ended);
}
