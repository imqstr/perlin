#pragma once
#include <optional>

namespace perlin::movement::vehicle {
    // What the server says a horse can do.
    struct HorseTraits {
        float speed = 0.1f, underwaterSpeed = 0.02f, lavaSpeed = 0.02f;
        std::optional<float> jumpStrength;
        bool hasGravity = true;
        bool canClimb = false, climbsWalls = false;
    };
}
