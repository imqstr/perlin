#pragma once

namespace perlin::movement {
    // How far up and how far ahead the player looks, from -1 to 1.
    struct LookHeight {
        float y = 0, ahead = 1;
    };
}
