#include "world/level/Level.hpp"
#include <gtest/gtest.h>
#include <array>
#include <random>
#include <unordered_set>
#include <algorithm>
using namespace perlin;
TEST(ChunkHash, SpreadsNeighbours) {
    constexpr size_t buckets = 65536;
    std::array<uint32_t, buckets> mixed{}, packed{};
    std::unordered_set<ChunkPos, ChunkPosHash> set;
    for (int z = -128; z < 128; ++z)
        for (int x = -128; x < 128; ++x) {
            const ChunkPos p{x, z};
            const uint64_t old = (uint64_t(uint32_t(x)) << 32) | uint32_t(z);
            ++packed[old & (buckets - 1)];
            ++mixed[ChunkPosHash{}(p) & (buckets - 1)];
            EXPECT_TRUE(set.insert(p).second);
        }
    for (int z = -128; z < 128; ++z)
        for (int x = -128; x < 128; ++x)
            EXPECT_TRUE(set.contains({x, z}));
    EXPECT_EQ(set.size(), buckets);
    const auto used = [](const auto& a) {
        return std::count_if(a.begin(), a.end(), [](auto v) {
            return v != 0;
        });
    };
    const auto peak = [](const auto& a) {
        return *std::max_element(a.begin(), a.end());
    };
    EXPECT_GT(used(mixed), 38000);
    EXPECT_LT(peak(mixed), 16);
}
