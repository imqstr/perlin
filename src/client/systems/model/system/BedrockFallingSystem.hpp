#pragma once
#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Falling.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void fallBedrock(Query<ReadWrite<Actor>, ReadWrite<Falling>, Without<Collected>> actors,
                     Shared<BlockCollision> blocks);
}
