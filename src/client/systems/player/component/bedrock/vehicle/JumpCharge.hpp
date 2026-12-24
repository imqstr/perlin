#pragma once
#include <cstdint>

namespace perlin::movement::vehicle {
    // The jump that a rider charges by holding the key. The ticks are negative while the horse rests.
    struct JumpCharge {
        int32_t ticks = 0;
        float power = 0;
        bool held = false;
    };
}
