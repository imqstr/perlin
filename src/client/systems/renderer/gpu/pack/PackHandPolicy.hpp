#pragma once
#include "client/systems/renderer/gpu/passes/UiTexturePolicy.hpp"
#include <cstddef>
#include <cstdint>

namespace perlin::gpu {
    inline constexpr uint8_t kUiAlphaBlend = 1;
    inline constexpr uint8_t kUiAdditiveBlend = 2;

    inline bool PackBinaryAlpha(const uint8_t* pixels, int width, int height, size_t pitch) {
        if (!pixels || width <= 0 || height <= 0 ||
            pitch < static_cast<size_t>(width) * ui_texture::kRgba8BytesPerPixel)
            return false;
        for (int y = 0; y < height; ++y) {
            const uint8_t* row = pixels + static_cast<size_t>(y) * pitch;
            for (int x = 0; x < width; ++x) {
                constexpr size_t alphaOffset = 3;
                const uint8_t alpha =
                    row[static_cast<size_t>(x) * ui_texture::kRgba8BytesPerPixel + alphaOffset];
                if (alpha != 0 && alpha != 255)
                    return false;
            }
        }
        return true;
    }
    // Vanilla blends hand meshes even for cutout skins. Iris requires these to
    // write G-buffers before deferred lighting, without alpha blending.
    inline bool PackOpaqueHand(bool binaryAlpha, uint8_t blend, bool premultiplied, bool customBlend,
                               bool depthWrite, bool solidSurface = false) {
        return (binaryAlpha || solidSurface) && blend == kUiAlphaBlend && !premultiplied && !customBlend &&
               depthWrite;
    }
}
