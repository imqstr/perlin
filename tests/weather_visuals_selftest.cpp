#include "client/systems/renderer/WeatherVisuals.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cmath>
using namespace perlin::weather_visuals;

TEST(WeatherVisuals, HidesCoveredRows) {
    // Sweep a slanted clipping plane across both complete and partial groups.
    for (int radius = 3; radius <= MaxRadius; ++radius) {
        for (int offset = -2 * radius; offset <= 2 * radius; ++offset) {
            float planes[6][4] = {{0.5f, -0.25f, 1, static_cast<float>(offset)},
                                  {-0.25f, 0.125f, -1, static_cast<float>(radius)}};
            unsigned mask = 0;
            for (int z = -radius; z <= radius; ++z) {
                if ((z + radius) % RowsPerGroup == 0)
                    mask = RowGroupMask(planes, 0, 0, 0, radius, z);
                for (int x = -radius; x <= radius; ++x) {
                    const float y0 = (x + z) / 2.0f;
                    const float y1 = static_cast<float>(radius);
                    const bool visible =
                        perlin::FrustumVisible(planes, x - .25f, y0, z - .25f, x + 1.25f, y1, z + 1.25f);
                    const bool grouped = mask != perlin::kFrustumOutside &&
                                         perlin::FrustumVisibleMasked(planes, mask, x - .25f, y0, z - .25f,
                                                                      x + 1.25f, y1, z + 1.25f);
                    EXPECT_EQ(visible, grouped);
                }
            }
        }
    }
}

TEST(WeatherVisuals, ColumnsAreReadOnce) {
    for (int centre : {-10000, -32, -1, 0, 31, 10000}) {
        bool used[perlin::weather_visuals::CacheSide * perlin::weather_visuals::CacheSide]{};
        for (int z = -15; z <= 15; ++z)
            for (int x = -15; x <= 15; ++x) {
                const auto slot = perlin::weather_visuals::ColumnIndex(centre + x, -centre + z);
                EXPECT_FALSE(used[slot]);
                used[slot] = true;
            }
    }
}

TEST(WeatherVisuals, OpacityAndFogFollowTheStorm) {
    EXPECT_NEAR(Opacity(false, 0, 10, 1), 1, 0.00001f);
    EXPECT_NEAR(Opacity(true, 0, 10, 1), 0.8f, 0.00001f);
    EXPECT_NEAR(Opacity(false, 100, 10, 1), 0.5f, 0.00001f);
    EXPECT_NEAR(Opacity(false, 200, 10, 1), 0.5f, 0.00001f);
    EXPECT_NEAR(Opacity(true, 200, 10, 1), 0.5f, 0.00001f);
    EXPECT_NEAR(Opacity(false, 100, 10, 0.5f), 0.25f, 0.00001f);
    EXPECT_NEAR(RainFog(1, 15, true), 1, 0.00001f);
    EXPECT_NEAR(RainFog(1, 0, true), 0, 0.00001f);
    EXPECT_NEAR(RainFog(0.5f, 6, true), 0.2f, 0.00001f);
    EXPECT_NEAR(RainFog(1, 15, false), 0, 0.00001f);
}

TEST(WeatherVisuals, RainFallsAtTheKnownSpeed) {
    EXPECT_NEAR(RainScroll(32, 0.5f, 0, 0, 0), -3.046875f, 0.00001f);
    EXPECT_NEAR(RainScroll(64, 0.5f, 0, 0, 0), -6.046875f, 0.00001f);
    EXPECT_NEAR(RainScroll(32, 0, 0, 0, 0.4f) - RainScroll(31, 0, 0, 0, 0.4f), -3.4f / 32, 0.00001f);
    EXPECT_NEAR(RainScroll(131072, 0.5f, 0, 0, 0), RainScroll(0, 0.5f, 0, 0, 0), 0.00001f);
    EXPECT_NEAR(RainScroll(32, 0.5f, 3, -7, 0.25f),
                std::fmod(-(32.5f + static_cast<float>((3u * 3u * 3121u + 3u * 45238971u +
                                                        uint32_t(-7) * uint32_t(-7) * 418711u +
                                                        uint32_t(-7) * 13761u) &
                                                       255u)) /
                              32 * 3.25f,
                          32.0f),
                0.00001f);
}

TEST(WeatherVisuals, FallbackTilesTileSeamlessly) {
    // An offline fallback must be sparse and have finite drops, not opaque
    // columns or stretched strips. Check across the repeating seam as well.
    for (bool snow : {false, true}) {
        const auto pixels = FallbackTile(snow);
        ASSERT_EQ(pixels.size(), TileWidth * TileHeight * 4);
        EXPECT_EQ(pixels, FallbackTile(snow));
        int active = 0, largestRun = 0;
        for (size_t i = 3; i < pixels.size(); i += 4)
            active += pixels[i] >= 26;
        for (int x = 0; x < TileWidth; ++x) {
            int run = 0;
            for (int y = 0; y < 2 * TileHeight; ++y) {
                if (pixels[((y % TileHeight) * TileWidth + x) * 4 + 3] >= 26)
                    largestRun = std::max(largestRun, ++run);
                else
                    run = 0;
            }
        }
        EXPECT_GT(active, 0);
        EXPECT_LT(active, TileWidth * TileHeight * (snow ? 0.015f : 0.035f));
        EXPECT_LE(largestRun, (snow ? 3 : 40));
    }
}

TEST(WeatherVisuals, ColumnsMoveIndependently) {
    EXPECT_EQ(ColumnSeed(0, 0), 0);
    EXPECT_EQ(ColumnSeed(-30000000, 30000000), 0xf1fcd200u);
    JavaRandom random;
    random.SetSeed(-17);
    const double first = random.NextGaussian();
    random.SetSeed(-17);
    EXPECT_EQ(random.NextGaussian(), first);
    for (bool snow : {false, true}) {
        const auto initial = SampleMotion(-117, 567, snow);
        const auto repeated = SampleMotion(-117, 567, snow);
        EXPECT_EQ(initial.rainSpeed, repeated.rainSpeed);
        EXPECT_EQ(initial.u, repeated.u);
        EXPECT_EQ(initial.uDrift, repeated.uDrift);
        EXPECT_EQ(initial.v, repeated.v);
        EXPECT_EQ(initial.vDrift, repeated.vDrift);
    }
}
