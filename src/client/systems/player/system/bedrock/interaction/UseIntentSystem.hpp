#pragma once
#include "client/systems/player/component/bedrock/interaction/PressAnswered.hpp"
#include "client/systems/player/component/bedrock/interaction/RepeatingUse.hpp"
#include "client/systems/player/component/bedrock/interaction/UseClock.hpp"
#include "client/systems/player/component/bedrock/interaction/UseFinished.hpp"
#include "client/systems/player/component/bedrock/interaction/UseInput.hpp"
#include "client/systems/player/component/bedrock/interaction/UseNeedsRelease.hpp"
#include "client/systems/player/component/bedrock/interaction/UseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/UseTarget.hpp"
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestUse(Query<Read<UseInput>, Read<UseTarget>, ReadWrite<UseClock>, Without<UsingItem>,
                          Maybe<PressAnswered, UseFinished, UseNeedsRelease, RepeatingUse>>
                        ready,
                    Change<PressAnswered> answered, Change<UseRequest> requests);
}
