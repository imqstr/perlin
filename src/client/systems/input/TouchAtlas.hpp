#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace perlin::touchlayout {
    // Pack the common point-sampled icons once. Large pack overrides and late
    // downloads can still use their original standalone textures.
    class TouchAtlas {
    public:
        static constexpr int side = 256;
        struct Region {
            int x = 0, y = 0;
        };
        bool Add(int width, int height, const uint8_t* src, Region& region) {
            if (width <= 0 || height <= 0 || width > 64 || height > 64)
                return false;
            const bool wrap = cursor + width + 2 > side;
            const int x = wrap ? 0 : cursor, y = wrap ? bottom : row;
            if (y + height + 2 > side)
                return false;
            if (pixels.empty())
                pixels.resize(side * side * 4);
            // Replicate the edge so sampling at exactly 0 or 1 still clamps.
            for (int j = -1; j <= height; ++j) {
                auto* dst = pixels.data() + ((y + j + 1) * side + x) * 4;
                const auto* line = src + std::clamp(j, 0, height - 1) * width * 4;
                std::memcpy(dst, line, 4);
                std::memcpy(dst + 4, line, width * 4);
                std::memcpy(dst + 4 + width * 4, line + (width - 1) * 4, 4);
            }
            cursor = x + width + 2;
            row = y;
            bottom = std::max(bottom, y + height + 2);
            region = {x + 1, y + 1};
            return true;
        }

        const uint8_t* Data() const {
            return pixels.empty() ? nullptr : pixels.data();
        }

    private:
        std::vector<uint8_t> pixels;
        int cursor = 0, row = 0, bottom = 0;
    };
}
