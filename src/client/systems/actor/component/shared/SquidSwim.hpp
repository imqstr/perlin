#pragma once

namespace perlin::entity {
    struct SquidSwim {
        float tentacles = 0.0f, prevTentacles = 0.0f; // radians
        float swimRoll = 0.0f, prevSwimRoll = 0.0f;   // degrees
        float strokePhase = 0.0f, strokeSpeed = 0.0f, rollSpeed = 0.0f;
    };
}
