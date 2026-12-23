#pragma once

namespace perlin::movement {
    // The jump that a rider charges by holding the key.
    struct HorseJump {
        int ticks = 0;
        float power = 0;
    };

    struct HorseJumpRequest {
        int power = 0;
    };
}
