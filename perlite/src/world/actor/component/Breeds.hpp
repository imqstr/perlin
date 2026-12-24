#pragma once

namespace perlin::server::actor {
    struct Breeds {
        int loveTicks = 0, cooldown = 0;
        bool whileSitting = false;
        float tameHealth = 0;
    };
}
