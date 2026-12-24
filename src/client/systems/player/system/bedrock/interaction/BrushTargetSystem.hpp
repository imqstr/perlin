#pragma once
#include "client/systems/player/component/bedrock/interaction/EndUseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/UseInput.hpp"
#include "client/systems/player/component/bedrock/interaction/UseTarget.hpp"
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestBrushStop(Query<Read<UseInput>, Read<UseTarget>, Read<UsingItem>> users,
                          Change<EndUseRequest> requests);
}
