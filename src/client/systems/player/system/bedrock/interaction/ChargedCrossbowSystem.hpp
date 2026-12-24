#pragma once
#include "client/systems/player/component/bedrock/interaction/CrossbowCharged.hpp"
#include "client/systems/player/component/bedrock/interaction/UseInput.hpp"
#include "client/systems/player/component/bedrock/interaction/UseNeedsRelease.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void holdBackChargedCrossbow(Query<Read<UseInput>, Has<CrossbowCharged>> loaded,
                                 Change<CrossbowCharged> charged, Change<UseNeedsRelease> needsRelease);
}
