#pragma once
#include "client/systems/player/component/EndUseRequest.hpp"
#include "client/systems/player/component/ServerStoppedUse.hpp"
#include "client/systems/player/component/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestServerUseStop(Query<Read<UsingItem>, Has<ServerStoppedUse>, Without<EndUseRequest>> stopped,
                              Change<ServerStoppedUse> reports, Change<EndUseRequest> requests);
}
