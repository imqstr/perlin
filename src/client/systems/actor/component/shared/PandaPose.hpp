#pragma once

namespace perlin::entity {
    struct PandaPose {
        float sitting = 0.0f, prevSitting = 0.0f;
        float lying = 0.0f, prevLying = 0.0f;
        int rollTicks = 0, sneezeTicks = 0;
    };
}
