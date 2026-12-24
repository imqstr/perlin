#pragma once

namespace perlin::server::player {
    struct Air {
        static constexpr int kFull = 300;

        int ticks = kFull;
    };
}
