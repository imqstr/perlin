#include "client/systems/renderer/gpu/pack/PackVisibilityPolicy.hpp"
#include "client/systems/gfx/FrustumPlanes.hpp"
#include <gtest/gtest.h>
#include <initializer_list>

TEST(PackVisibility, ShadowRuns) {
    using namespace perlin;
    using namespace perlin::gpu;
    struct Frustum {
        float planes[6][4]{};
    };
    struct Run {
        uint32_t page, first, count;
    };
    std::vector<Run> input{{1, 12, 6}, {0, 6, 6}, {1, 6, 6}}, prior, output;
    EXPECT_TRUE(UpdateShadowRuns(input, prior, output));
    ASSERT_EQ(output.size(), 2);
    EXPECT_EQ(output[1].first, 6);
    EXPECT_EQ(output[1].count, 12);
    EXPECT_FALSE(UpdateShadowRuns(input, prior, output));
    input[0].page = 2;
    EXPECT_TRUE(UpdateShadowRuns(input, prior, output));
    ASSERT_EQ(output.size(), 3);
    input[0].count = 18;
    EXPECT_TRUE(UpdateShadowRuns(input, prior, output));
    EXPECT_EQ(output.back().count, 18);
    input.clear();
    EXPECT_TRUE(UpdateShadowRuns(input, prior, output));
    EXPECT_TRUE(output.empty());
}

TEST(PackVisibility, PaddedFrustum) {
    using namespace perlin;
    using namespace perlin::gpu;
    struct Frustum {
        float planes[6][4]{};
    };
    Frustum f{};
    f.planes[0][0] = 1.0f;
    auto padded = PackTerrainFrustum(f, true);
    EXPECT_FALSE(FrustumVisible(f.planes, -3, 0, 0, -1, 1, 1));
    EXPECT_TRUE(FrustumVisible(padded.planes, -3, 0, 0, -1, 1, 1));
    EXPECT_FALSE(FrustumVisible(padded.planes, -4, 0, 0, -3, 1, 1));
    auto disabled = PackTerrainFrustum(f, false);
    EXPECT_TRUE(FrustumVisible(disabled.planes, -1000, 0, 0, -999, 1, 1));
    for (bool programmable : {false, true})
        for (bool requested : {false, true})
            for (bool valid : {false, true})
                EXPECT_EQ(PackViewShadowCull(programmable, requested, valid),
                          (!programmable && requested && valid));
}

TEST(PackVisibility, ShadowSelectionIsCached) {
    using namespace perlin;
    using namespace perlin::gpu;
    PackShadowSelection s{};
    std::optional<PackShadowSelection> cache;
    EXPECT_NE(cache, s);
    cache = s;
    EXPECT_EQ(cache, s);
    const auto changed = [&](auto update) {
        auto other = s;
        update(other);
        EXPECT_NE(cache, other);
    };
    changed([](auto& k) {
        ++k.epoch;
    });
    changed([](auto& k) {
        k.partial = true;
    });
    changed([](auto& k) {
        k.translucent = true;
    });
    changed([](auto& k) {
        k.programmable = true;
    });
    changed([](auto& k) {
        k.camZ = 0.001f;
    });
    changed([](auto& k) {
        k.lightPlanes[3][2] = 0.01;
    });
    changed([](auto& k) {
        k.viewPlanes[5][3] = 1;
    });
    changed([](auto& k) {
        k.shifts[2] = 1;
    });
    changed([](auto& k) {
        k.cacheSolid = true;
    });
    cache.reset();
    EXPECT_NE(cache, s);
}
