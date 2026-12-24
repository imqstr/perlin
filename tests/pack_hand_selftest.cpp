#include "client/systems/renderer/gpu/pack/PackHandPolicy.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace {
    bool CheckTextureAlpha() {
        using perlin::gpu::PackBinaryAlpha;
        constexpr size_t pitch = 12;
        constexpr size_t alpha = 3;
        std::array<uint8_t, 2 * pitch> pixels{};
        pixels[alpha] = 255;
        pixels[pitch + alpha] = 255;
        pixels[8 + alpha] = 127; // Row padding is outside the texture.
        for (int value = 0; value < 256; ++value) {
            pixels[4 + alpha] = static_cast<uint8_t>(value);
            if (PackBinaryAlpha(pixels.data(), 2, 2, pitch) != (value == 0 || value == 255))
                return false;
        }
        if (PackBinaryAlpha(pixels.data(), 2, 1, 7))
            return false;
        pixels[pitch + alpha] = 127;
        return !PackBinaryAlpha(pixels.data(), 2, 2, pitch) && !PackBinaryAlpha(nullptr, 2, 2, pitch);
    }

    bool CheckHandPass(bool solidSurface) {
        constexpr int binaryAlpha = 1, premultiplied = 2, customBlend = 4, depthWrite = 8;
        constexpr uint8_t alphaBlend = 1;
        for (int mask = 0; mask < 16; ++mask) {
            // A solid arm can share a texture with a translucent sleeve.
            const bool opaque = mask == (binaryAlpha | depthWrite) || (solidSurface && mask == depthWrite);
            for (uint8_t blend = 0; blend < 3; ++blend) {
                const bool actual =
                    perlin::gpu::PackOpaqueHand(mask & binaryAlpha, blend, mask & premultiplied,
                                                mask & customBlend, mask & depthWrite, solidSurface);
                if (!solidSurface &&
                    actual != perlin::gpu::PackOpaqueHand(mask & binaryAlpha, blend, mask & premultiplied,
                                                          mask & customBlend, mask & depthWrite))
                    return false;
                if (actual != (opaque && blend == alphaBlend))
                    return false;
            }
        }
        return true;
    }
}

int main() {
    if (!CheckTextureAlpha() || !CheckHandPass(false) || !CheckHandPass(true))
        return 1;
    std::puts("hand alpha and blend policy passed");
}
