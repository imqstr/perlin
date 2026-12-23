#pragma once
#include "client/systems/model/component/Actor.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void startTick(Query<ReadWrite<Actor>> actors);
}
