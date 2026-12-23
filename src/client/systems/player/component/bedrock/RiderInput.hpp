#pragma once

namespace perlin::movement {
    struct RiderInput {
        float forward = 0, strafe = 0;
        bool jump = false;
        float yaw = 0, pitch = 0;
    };
}
