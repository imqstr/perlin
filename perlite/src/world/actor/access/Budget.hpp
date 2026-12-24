#pragma once

namespace perlin::server::actor {
    // What all actors of a dimension together may still do in this tick.
    struct Budget {
        int pathSearches = 8;
        int fuseSounds = 16;
        int blastEffects = 24;
    };
}
