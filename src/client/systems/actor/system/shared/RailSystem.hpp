#pragma once
#include "client/systems/actor/component/shared/RailRide.hpp"
#include "client/systems/actor/component/shared/BlockCollision.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void followRails(Query<Read<Transform>, ReadWrite<RailRide>> carts, Shared<BlockCollision> blocks);
}
