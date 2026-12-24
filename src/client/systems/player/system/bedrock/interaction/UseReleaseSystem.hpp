#pragma once
#include "client/systems/player/component/bedrock/interaction/EndUseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/UseInput.hpp"
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestUseRelease(Query<Read<UseInput>, Read<UsingItem>> users, Change<EndUseRequest> requests);
}
