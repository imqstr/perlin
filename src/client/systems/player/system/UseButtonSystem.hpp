#pragma once
#include "client/systems/player/component/RepeatingUse.hpp"
#include "client/systems/player/component/UseFinished.hpp"
#include "client/systems/player/component/UseInput.hpp"
#include "client/systems/player/component/UseNeedsRelease.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void forgetReleasedUse(Query<Read<UseInput>> users, Change<UseFinished> finished,
                           Change<UseNeedsRelease> needsRelease, Change<RepeatingUse> repeating);
}
