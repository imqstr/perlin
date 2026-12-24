#pragma once
#include "client/systems/player/component/bedrock/interaction/EndUseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/UseClock.hpp"
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestUseCompletion(Query<Read<UsingItem>, Read<UseClock>, Without<EndUseRequest>> users,
                              Change<EndUseRequest> requests);
}
