#pragma once

namespace perlin::movement {
    struct JavaSprint {
        int tapTicks = 0;
        // Only 1.8.9 ends a sprint after some time.
        int ticksLeft = 0;
    };
}
