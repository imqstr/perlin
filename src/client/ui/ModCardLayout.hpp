#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace perlin::ui {
    namespace mod_badge {
        inline constexpr int kLoading = 0;
        inline constexpr int kAttention = 1;
        inline constexpr int kRunning = 2;
        inline constexpr int kDisabled = 3;
    }

    struct ModCardHeader {
        float titleX, titleW, badgeX, badgeW;
    };
    // Reserve separate non-overlapping columns even for long/untrusted names,
    // narrow displays, and translated state badges. The title gets first claim
    // on space; a clipped badge must never expand into the neighboring panel.
    inline ModCardHeader PlaceModHeader(float x, float width, float badgeWidth) {
        width = std::max(0.0f, std::floor(width));
        constexpr float minWidthWithBadge = 30.0f;
        constexpr float maxBadgeFraction = 0.45f;
        const float gap = badgeWidth > 0 && width >= minWidthWithBadge ? 4.0f : 0.0f;
        const float badge =
            gap ? std::min(std::ceil(badgeWidth), std::floor(width * maxBadgeFraction)) : 0.0f;
        return {x, std::max(0.0f, width - badge - gap), x + width - badge, badge};
    }
    inline constexpr std::array<uint8_t, 16 * 16 * 4> DefaultModIcon() {
        std::array<uint8_t, 16 * 16 * 4> out{};
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) {
                // 10x10 glyph, equal three-pixel margins, no bullet protrusions.
                const bool bar =
                    x >= 3 && x <= 12 && ((y >= 3 && y <= 4) || (y >= 7 && y <= 8) || (y >= 11 && y <= 12));
                const int i = (y * 16 + x) * 4;
                out[i] = bar ? 255 : 14;
                out[i + 1] = bar ? 255 : 82;
                out[i + 2] = 255;
                out[i + 3] = 255;
            }
        return out;
    }
}
