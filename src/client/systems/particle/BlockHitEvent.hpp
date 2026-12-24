#pragma once

#include <cstdint>
#include <optional>

namespace perlin::particle {
    struct BlockHitEvent {
        int32_t runtimeId;
        int face;
    };

    constexpr std::optional<BlockHitEvent> DecodeBlockHit(int event, int32_t data) {
        if (event >= 3603 && event <= 3608)
            return BlockHitEvent{data, event - 3603};
        if (event == 2014) {
            const int face = static_cast<uint32_t>(data) >> 24;
            if (face < 6)
                return BlockHitEvent{data & 0xffff, face};
        }
        return std::nullopt;
    }
}
