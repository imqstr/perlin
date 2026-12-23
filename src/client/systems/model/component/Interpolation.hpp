#pragma once
#include "client/systems/model/component/Pose.hpp"

#include <optional>

namespace perlin::entity {
    struct Interpolation {
        struct Target : Pose {
            int steps = 0;
            bool forceCompletion = false;
        };
        Target target;
        std::optional<Target> queued;
    };
}
