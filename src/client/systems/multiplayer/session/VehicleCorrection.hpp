#pragma once
#include <cstdint>
#include <optional>

namespace perlin::session {
    struct VehicleCorrection {
        uint64_t tick = 0;
        float pos[3] = {0, 0, 0};
        float delta[3] = {0, 0, 0};
        float rotation[2] = {0, 0};
        std::optional<float> angularVelocity;
        bool onGround = false;
    };
}
