#include "client/systems/renderer/gpu/pack/PackHandPolicy.hpp"

#include <gtest/gtest.h>
#include <array>
#include <cstddef>
#include <cstdint>

namespace {
    TEST(PackHand, TextureAlpha) {
        using perlin::gpu::PackBinaryAlpha;
        constexpr size_t pitch = 12;
        constexpr size_t alpha = 3;
        std::array<uint8_t, 2 * pitch> pixels{};
        pixels[alpha] = 255;
        pixels[pitch + alpha] = 255;
        pixels[8 + alpha] = 127; // Row padding is outside the texture.
        for (int value = 0; value < 256; ++value) {
            pixels[4 + alpha] = static_cast<uint8_t>(value);
            EXPECT_EQ(PackBinaryAlpha(pixels.data(), 2, 2, pitch), value == 0 || value == 255) << value;
        }
        EXPECT_FALSE(PackBinaryAlpha(pixels.data(), 2, 1, 7));
        pixels[pitch + alpha] = 127;
        EXPECT_FALSE(PackBinaryAlpha(pixels.data(), 2, 2, pitch));
        EXPECT_FALSE(PackBinaryAlpha(nullptr, 2, 2, pitch));
    }

    TEST(PackHand, OpaquePass) {
        for (const bool solidSurface : {false, true}) {
            constexpr int binaryAlpha = 1, premultiplied = 2, customBlend = 4, depthWrite = 8;
            constexpr uint8_t alphaBlend = 1;
            for (int mask = 0; mask < 16; ++mask) {
                // A solid arm can share a texture with a translucent sleeve.
                const bool opaque =
                    mask == (binaryAlpha | depthWrite) || (solidSurface && mask == depthWrite);
                for (uint8_t blend = 0; blend < 3; ++blend) {
                    const bool actual =
                        perlin::gpu::PackOpaqueHand(mask & binaryAlpha, blend, mask & premultiplied,
                                                    mask & customBlend, mask & depthWrite, solidSurface);
                    if (!solidSurface)
                        EXPECT_EQ(actual,
                                  perlin::gpu::PackOpaqueHand(mask & binaryAlpha, blend, mask & premultiplied,
                                                              mask & customBlend, mask & depthWrite));
                    EXPECT_EQ(actual, opaque && blend == alphaBlend)
                        << "mask " << mask << " blend " << int(blend) << " solid " << solidSurface;
                }
            }
        }
    }
}
