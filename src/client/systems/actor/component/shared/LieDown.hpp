#pragma once

namespace perlin::entity {
    struct LieDown {
        float lieDown = 0.0f, prevLieDown = 0.0f;
        float tailLieDown = 0.0f, prevTailLieDown = 0.0f;
        bool besideSleeper = false;
    };
}
