#pragma once
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/SpinAttack.hpp"
#include "client/systems/player/component/bedrock/Upright.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void markUpright(
        Query<Read<physics::State>, Without<Gliding, Passenger, SpinAttack, Spectator, Swimming>> walkers,
        Change<Upright> upright);
}
