#pragma once
#include "client/systems/player/component/shared/ForwardPush.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void pushForward(Query<Read<physics::MoveVector>, ReadWrite<ForwardPush>> actors);
}
