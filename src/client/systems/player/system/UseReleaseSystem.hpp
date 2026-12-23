#pragma once
#include "client/systems/player/component/EndUseRequest.hpp"
#include "client/systems/player/component/UseInput.hpp"
#include "client/systems/player/component/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestUseRelease(Query<Read<UseInput>, Read<UsingItem>> users, Change<EndUseRequest> requests);
}
