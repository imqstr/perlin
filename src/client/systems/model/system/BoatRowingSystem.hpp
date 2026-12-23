#pragma once
#include "client/systems/model/EntityTracker.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void rowBoats(Query<ReadWrite<Actor>> actors);
}
