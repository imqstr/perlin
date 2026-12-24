#pragma once

namespace perlin::entity {
    struct WolfPose {
        float shake = 0.0f, prevShake = 0.0f;
        float headRoll = 0.0f, prevHeadRoll = 0.0f;
        bool shaking = false;
    };
}
