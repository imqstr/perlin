#pragma once

namespace perlin::movement {
    // The ticks until a held jump key jumps again.
    struct JumpDelay {
        int ticks = 0;
    };
}
