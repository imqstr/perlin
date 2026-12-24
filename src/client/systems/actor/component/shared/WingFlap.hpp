#pragma once

namespace perlin::entity {
    struct WingFlap {
        float wingPosition = 0.0f, prevWingPosition = 0.0f;
        float wingSpeed = 0.0f, prevWingSpeed = 0.0f;
        float wingPush = 1.0f;
    };
}
