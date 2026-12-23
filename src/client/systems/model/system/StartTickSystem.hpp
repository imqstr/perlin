#pragma once
#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/model/component/Ticked.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void startTick(Query<Read<Transform>, ReadWrite<PreviousTransform>, ReadWrite<Actor>> actors,
                   Change<Ticked> ticked);
}
