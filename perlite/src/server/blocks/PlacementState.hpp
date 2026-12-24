#pragma once
#include <cstdint>

namespace perlin::server {
    // The face a block is placed against, where it was clicked and how the player looks.
    struct PlacementAim {
        int face = 1;
        double clickY = 0.5;
        float yaw = 0, pitch = 0;
    };

    // The states a block takes when it is placed, as the client predicts them.
    uint16_t OrientedState(uint16_t base, const PlacementAim& aim);
    // The horizontal face towards which a player with this yaw looks.
    int Looking(float yaw);
}
