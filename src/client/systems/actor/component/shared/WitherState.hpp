#pragma once

namespace perlin::entity {
    struct WitherState {
        int invulnerableTicks = 0;
        bool aerialAttack = true;
        float spawnOverlay = 1.0f;
    };
}
