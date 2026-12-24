#pragma once
#include "client/systems/player/component/bedrock/interaction/EndUseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/HeldItem.hpp"
#include "client/systems/player/component/bedrock/interaction/RepeatingUse.hpp"
#include "client/systems/player/component/bedrock/interaction/UseFinished.hpp"
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void cancelChangedUse(Query<Read<HeldItem>, Read<UsingItem>> users,
                          Query<Read<HeldItem>, Read<UseFinished>> finished, Query<Read<HeldItem>> holders,
                          Change<EndUseRequest> requests, Change<RepeatingUse> repeating);
}
