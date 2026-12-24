#pragma once

namespace perlin::movement {
    // How deep the feet are in each fluid, in blocks.
    struct FluidDepth {
        double water = 0, lava = 0;
    };
}
