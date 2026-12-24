#pragma once
#include "client/systems/player/component/bedrock/interaction/EndUseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/RepeatingUse.hpp"
#include "client/systems/player/component/bedrock/interaction/UseFinished.hpp"
#include "client/systems/player/component/bedrock/interaction/UseNeedsRelease.hpp"
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void applyUseEnd(Query<Read<EndUseRequest>, Maybe<UsingItem>> ending, Change<EndUseRequest> requests,
                     Change<UsingItem> users, Change<UseFinished> finished,
                     Change<UseNeedsRelease> needsRelease, Change<RepeatingUse> repeating);
}
