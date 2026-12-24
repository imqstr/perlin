#pragma once
#include "client/systems/actor/component/shared/Properties.hpp"
#include "client/systems/actor/component/java/Rowing.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void rowBoats(Query<ReadWrite<Rowing>, Maybe<Properties>> boats);
}
