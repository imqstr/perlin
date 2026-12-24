#pragma once

namespace perlin::movement::vehicle {
    // A released jump waits until the horse stands on the ground.
    struct PendingJump {
        float scale = 0;
    };
}
