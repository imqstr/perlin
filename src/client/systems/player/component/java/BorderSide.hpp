#pragma once

namespace perlin::movement {
    // Changes one block away from the world border, on either side.
    struct BorderSide {
        bool outside = false;
    };
}
