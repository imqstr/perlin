#pragma once

namespace perlin::movement {
    struct StatusEffects {
        // One more than the amplifier. Zero means that the effect is absent.
        int levitation = 0, jumpBoost = 0;
        bool slowFalling = false, dolphinsGrace = false, weaving = false;
    };
}
