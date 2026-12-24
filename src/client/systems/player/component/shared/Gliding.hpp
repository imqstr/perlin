#pragma once

namespace perlin::movement {
    struct Gliding {
        int ticks = 0;
        bool lifting = false;

        // The key press that started the glide must not end it.
        bool hearsJump() const {
            return ticks > 10;
        }
    };
}
