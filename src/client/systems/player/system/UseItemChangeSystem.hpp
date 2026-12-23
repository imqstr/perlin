#pragma once
#include "client/systems/player/component/EndUseRequest.hpp"
#include "client/systems/player/component/HeldItem.hpp"
#include "client/systems/player/component/RepeatingUse.hpp"
#include "client/systems/player/component/UseFinished.hpp"
#include "client/systems/player/component/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void cancelChangedUse(Query<Read<HeldItem>, Read<UsingItem>> users,
                          Query<Read<HeldItem>, Read<UseFinished>> finished, Query<Read<HeldItem>> holders,
                          Change<EndUseRequest> requests, Change<RepeatingUse> repeating);
}
