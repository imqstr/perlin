#pragma once
#include "client/systems/player/component/PressAnswered.hpp"
#include "client/systems/player/component/StartsOnPress.hpp"
#include "client/systems/player/component/UseClock.hpp"
#include "client/systems/player/component/UseInput.hpp"
#include "client/systems/player/component/UseNeedsRelease.hpp"
#include "client/systems/player/component/UseRequest.hpp"
#include "client/systems/player/component/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestPressedUse(
        Query<Read<UseInput>, Read<UseClock>, Has<StartsOnPress>, Without<UsingItem, UseNeedsRelease>> ready,
        Change<PressAnswered> answered, Change<UseRequest> requests);
}
