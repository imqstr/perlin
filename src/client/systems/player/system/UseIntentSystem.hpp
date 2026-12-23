#pragma once
#include "client/systems/player/component/PressAnswered.hpp"
#include "client/systems/player/component/RepeatingUse.hpp"
#include "client/systems/player/component/UseClock.hpp"
#include "client/systems/player/component/UseFinished.hpp"
#include "client/systems/player/component/UseInput.hpp"
#include "client/systems/player/component/UseNeedsRelease.hpp"
#include "client/systems/player/component/UseRequest.hpp"
#include "client/systems/player/component/UseTarget.hpp"
#include "client/systems/player/component/UsingItem.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void requestUse(Query<Read<UseInput>, Read<UseTarget>, ReadWrite<UseClock>, Without<UsingItem>,
                          Maybe<PressAnswered, UseFinished, UseNeedsRelease, RepeatingUse>>
                        ready,
                    Change<PressAnswered> answered, Change<UseRequest> requests);
}
