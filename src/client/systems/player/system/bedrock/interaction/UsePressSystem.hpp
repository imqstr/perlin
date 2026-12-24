#pragma once
#include "client/systems/player/component/bedrock/interaction/PressAnswered.hpp"
#include "client/systems/player/component/bedrock/interaction/StartsOnPress.hpp"
#include "client/systems/player/component/bedrock/interaction/UseClock.hpp"
#include "client/systems/player/component/bedrock/interaction/UseInput.hpp"
#include "client/systems/player/component/bedrock/interaction/UseNeedsRelease.hpp"
#include "client/systems/player/component/bedrock/interaction/UseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestPressedUse(
        Query<Read<UseInput>, Read<UseClock>, Has<StartsOnPress>, Without<UsingItem, UseNeedsRelease>> ready,
        Change<PressAnswered> answered, Change<UseRequest> requests);
}
