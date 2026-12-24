#include "client/systems/blocks/BiomeTints.hpp"
#include "client/systems/blocks/GrassSideBase.hpp"

#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <vector>

TEST(GrassSideBase, TintsTheMaskedPixels) {
    using namespace perlin;

    // Texel 0 is grey grass artwork under the mask, texel 1 is dirt outside it,
    // texel 2 sits exactly on the mask threshold and texel 3 just below it.
    std::vector<uint8_t> tile = {
        120, 120, 120, 255,                      //
        121, 85,  58,  0,                        //
        200, 200, 200, kGrassMaskAlphaThreshold, //
        90,  60,  40,  kGrassMaskAlphaThreshold - 1,
    };
    const std::array<float, 3> grass = {0.5f, 1.0f, 0.25f};
    TintGrassSideBase(tile, grass);

    const std::vector<uint8_t> expected = {
        60,  120, 30, 255, //
        121, 85,  58, 255, //
        100, 200, 50, 255, //
        90,  60,  40, 255,
    };
    EXPECT_EQ(tile, expected);
}

TEST(GrassSideBase, UsesTheDefaultGrassColor) {
    using namespace perlin;

    // The default grass color never darkens a grass texel to the grey seam colour and keeps it in range.
    std::vector<uint8_t> white = {255, 255, 255, 255};
    TintGrassSideBase(white, BiomeTints::kDefaultGrass);
    EXPECT_EQ(white[0], 0x91);
    EXPECT_EQ(white[1], 0xbd);
    EXPECT_EQ(white[2], 0x59);
    EXPECT_EQ(white[3], 255);
}
