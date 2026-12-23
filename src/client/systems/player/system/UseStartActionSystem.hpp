#pragma once
#include "client/systems/player/component/RepeatingUse.hpp"
#include "client/systems/player/component/StartUseRequest.hpp"
#include "client/systems/player/component/UseFinished.hpp"
#include "client/systems/player/component/UseNeedsRelease.hpp"
#include "client/systems/player/component/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void applyUseStart(Query<Read<StartUseRequest>> starting, Change<StartUseRequest> requests,
                       Change<UsingItem> users, Change<UseFinished> finished,
                       Change<UseNeedsRelease> needsRelease, Change<RepeatingUse> repeating);
}
