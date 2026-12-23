#pragma once
#include "client/systems/model/component/Properties.hpp"
#include "client/systems/model/component/Rowing.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void rowBoats(Query<ReadWrite<Rowing>, Maybe<Properties>> boats);
}
