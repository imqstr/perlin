#pragma once

namespace perlin::movement {
    // The size that the server gave the body. It lasts until the player changes the pose.
    struct GivenSize {
        float width = 0.6f, height = 1.8f;
    };
}
