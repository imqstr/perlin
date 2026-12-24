#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace perlin::gpu::ui_texture {
    inline constexpr size_t kRgba8BytesPerPixel = 4;

    constexpr uint32_t MaxMips(uint32_t width, uint32_t height) {
        return std::bit_width(std::max(width, height));
    }

    constexpr uint32_t MipExtent(uint32_t extent, uint32_t level) {
        return level < std::numeric_limits<uint32_t>::digits ? std::max(1u, extent >> level) : 1;
    }

    constexpr bool ValidUpdate(uint32_t width, uint32_t height, int x, int y, int updateWidth,
                               int updateHeight, int rowBytes) {
        if (x < 0 || y < 0 || updateWidth <= 0 || updateHeight <= 0 || rowBytes < 0)
            return false;
        const auto left = static_cast<uint32_t>(x), top = static_cast<uint32_t>(y);
        const auto updatePixels = static_cast<uint32_t>(updateWidth);
        const uint64_t packedRowBytes = uint64_t{updatePixels} * kRgba8BytesPerPixel;
        // A zero pitch requests tightly packed rows. The upload API takes a 32-bit pitch.
        return left <= width && top <= height && updatePixels <= width - left &&
               static_cast<uint32_t>(updateHeight) <= height - top && packedRowBytes <= UINT32_MAX &&
               (rowBytes == 0 || static_cast<uint64_t>(rowBytes) >= packedRowBytes);
    }

    constexpr bool ValidBinding(uint32_t id, bool available) {
        return id == 0 || available;
    }

    // Packed RGBA8 mip snapshots. Zero indicates an invalid or overflowing description.
    constexpr size_t PackedBytes(uint32_t width, uint32_t height, uint32_t levels) {
        if (!width || !height || !levels || levels > MaxMips(width, height))
            return 0;
        size_t total = 0;
        for (uint32_t level = 0; level < levels; ++level) {
            const uint64_t pixels = uint64_t{MipExtent(width, level)} * MipExtent(height, level);
            if (pixels > (std::numeric_limits<size_t>::max() - total) / kRgba8BytesPerPixel)
                return 0;
            total += static_cast<size_t>(pixels) * kRgba8BytesPerPixel;
        }
        return total;
    }
}
