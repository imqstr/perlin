#pragma once
#include "client/systems/player/component/bedrock/interaction/EndUseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/ServerStoppedUse.hpp"
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestServerUseStop(Query<Read<UsingItem>, Has<ServerStoppedUse>, Without<EndUseRequest>> stopped,
                              Change<ServerStoppedUse> reports, Change<EndUseRequest> requests);
}
