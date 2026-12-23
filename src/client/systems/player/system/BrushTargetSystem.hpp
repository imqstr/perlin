#pragma once
#include "client/systems/player/component/EndUseRequest.hpp"
#include "client/systems/player/component/UseInput.hpp"
#include "client/systems/player/component/UseTarget.hpp"
#include "client/systems/player/component/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestBrushStop(Query<Read<UseInput>, Read<UseTarget>, Read<UsingItem>> users,
                          Change<EndUseRequest> requests);
}
