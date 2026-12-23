#pragma once
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/component/Upright.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void markUpright(Query<Read<physics::State>, Without<Flying, Gliding, Passenger, Swimming>> walkers,
                     Change<Upright> upright);
}
