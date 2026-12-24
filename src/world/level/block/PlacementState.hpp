#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace perlin {
    class BlockRegistry;

    // The face a block is placed against, where it was clicked and how the player looks.
    struct PlacementAim {
        int face = 1;
        double clickY = 0.5;
        float yaw = 0, pitch = 0;
    };

    // The other half of a door, a tall plant or a bed, seen from one half.
    struct OtherHalf {
        std::array<int, 3> offset{};
        uint16_t block = 0;
    };

    // The states a block takes when it is placed, as the client predicts them.
    uint16_t OrientedState(BlockRegistry& registry, uint16_t base, const PlacementAim& aim);
    // The horizontal face towards which a player with this yaw looks.
    int Looking(float yaw);
    std::optional<OtherHalf> OtherHalfOf(BlockRegistry& registry, uint16_t block);
    // Only the lower half of a door knows whether it is open, so the rest of the state may differ.
    bool IsOtherHalf(const BlockRegistry& registry, uint16_t block, const OtherHalf& half);
}
