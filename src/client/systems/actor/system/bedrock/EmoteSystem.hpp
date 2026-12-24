#pragma once
#include "client/systems/actor/component/bedrock/Emoting.hpp"
#include "client/systems/actor/component/shared/PreviousTransform.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void stopEmotesOnMovement(Query<ReadWrite<Emoting>, Read<Transform>, Read<PreviousTransform>> actors);
}
