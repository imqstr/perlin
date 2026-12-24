#pragma once

namespace perlin::server::player {
    struct Food {
        static constexpr int kFull = 20;

        int level = kFull;
        float saturation = 5.0f;
        float exhaustion = 0.0f;
        int timer = 0; // ticks towards the next healing or starving
    };
}
