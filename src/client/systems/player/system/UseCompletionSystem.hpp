#pragma once
#include "client/systems/player/component/EndUseRequest.hpp"
#include "client/systems/player/component/UseClock.hpp"
#include "client/systems/player/component/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestUseCompletion(Query<Read<UsingItem>, Read<UseClock>, Without<EndUseRequest>> users,
                              Change<EndUseRequest> requests);
}
