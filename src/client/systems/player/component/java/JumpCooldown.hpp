#pragma once

namespace perlin::movement {
    // Keeps a held key from jumping again at once. Letting go ends it.
    struct JumpCooldown {
        int ticks = 10;
    };
}
