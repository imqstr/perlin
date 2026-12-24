#pragma once
#include "client/systems/actor/component/shared/ActorPose.hpp"

#include <optional>

namespace perlin::entity {
    struct Interpolation {
        struct Target : ActorPose {
            int steps = 0, turnSteps = 0;
            bool forceCompletion = false;
        };
        Target target;
        std::optional<Target> queued;
    };
}
