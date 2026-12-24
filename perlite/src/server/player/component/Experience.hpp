#pragma once

namespace perlin::server::player {
    struct Experience {
        int level = 0;
        float progress = 0.0f;
        int total = 0;

        // The points that lead from this level to the next.
        int ToNext() const {
            return level >= 30 ? 112 + (level - 30) * 9 : level >= 15 ? 37 + (level - 15) * 5 : 7 + level * 2;
        }
    };
}
