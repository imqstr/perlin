#pragma once
#include <cstdint>

namespace perlin::entity {
    struct LightningLifetime {
        // Bedrock lightning normally despawns within three quarters of a second.
        static constexpr uint64_t maxTicks = 15;
        uint64_t expiresAtTick;
    };
}
