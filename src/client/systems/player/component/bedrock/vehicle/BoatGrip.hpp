#pragma once

namespace perlin::movement::vehicle {
    // What the boat rests on. The paddles need something to push against.
    struct BoatGrip {
        float friction = 1.0f;
        bool canRow = true;
    };
}
