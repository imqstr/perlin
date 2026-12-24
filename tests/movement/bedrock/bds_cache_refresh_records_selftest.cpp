#include "world/movement/CollisionCache.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockCacheRefreshRecords, MatchTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_cache_refresh_records.txt"));
    ASSERT_TRUE(input);
    int cases = 0, constructors = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        if (kind == 'I') {
            const CollisionCache cache;
            for (int axis = 0; axis < 6; ++axis) {
                uint32_t expected;
                ASSERT_TRUE(row >> expected);
                EXPECT_EQ(std::bit_cast<uint32_t>(cache.region[axis]), expected);
            }
            std::string extra;
            ASSERT_FALSE(row >> extra);
            ++constructors;
            continue;
        }
        ASSERT_EQ(kind, 'R');
        std::array<uint32_t, 19> words{};
        std::array<uint32_t, 11> result{};
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        for (auto& word : result)
            ASSERT_TRUE(row >> word);
        ASSERT_LE(words[17], 2);
        ASSERT_LE(words[18], 1);
        ASSERT_LE(result[9], 1);
        ASSERT_LE(result[10], 32);
        std::vector<std::array<uint32_t, 6>> expectedQueries(result[10]), visited;
        for (auto& query : expectedQueries)
            for (auto& word : query)
                ASSERT_TRUE(row >> word);
        uint32_t outputCount;
        ASSERT_TRUE(row >> outputCount);
        ASSERT_LE(outputCount, 128);
        std::vector<std::array<uint32_t, 6>> expectedBoxes(outputCount);
        std::vector<CachedBlockMetadata> expectedBlocks(outputCount);
        for (size_t i = 0; i < outputCount; ++i) {
            for (auto& word : expectedBoxes[i])
                ASSERT_TRUE(row >> word);
            std::array<uint32_t, 3> pos;
            ASSERT_TRUE(row >> expectedBlocks[i].block >> pos[0] >> pos[1] >> pos[2]);
            expectedBlocks[i].position = {std::bit_cast<int32_t>(pos[0]), std::bit_cast<int32_t>(pos[1]),
                                          std::bit_cast<int32_t>(pos[2])};
        }
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto f = [&](int i) {
            return std::bit_cast<float>(words[i]);
        };
        const auto search = SearchMovement({f(2), f(3), f(4), f(5), f(6), f(7)}, {f(8), f(9), f(10)}, f(1));
        CollisionCache cache;
        cache.region = {f(11), f(12), f(13), f(14), f(15), f(16)};
        cache.preserveHorizontalMotion = words[18] != 0;
        for (uint32_t i = 0; i < words[17]; ++i) {
            const float low = static_cast<float>(i), high = static_cast<float>(i + 1);
            cache.shapes.push_back({low, low, low, high, high, high});
            cache.blocks.push_back({0x98700000000ULL + i, {-1, static_cast<int32_t>(i), 100}});
        }
        const auto pattern = words[0];
        RefreshCollisionCache(cache, search.region, [&](const CollisionBox& box) {
            const uint32_t ordinal = static_cast<uint32_t>(visited.size());
            std::array<uint32_t, 6> query{};
            for (int axis = 0; axis < 6; ++axis)
                query[axis] = std::bit_cast<uint32_t>(box[axis]);
            visited.push_back(query);
            std::vector<CollisionRecord> records;
            for (uint32_t i = 0; i < (pattern / 8 + pattern + ordinal) % 4; ++i) {
                const uint64_t block =
                    (pattern + i) % 3 ? 0x12300000000ULL + ((ordinal + 1) << 8) + i + 1 : 0;
                records.push_back({box,
                                   {block,
                                    {static_cast<int32_t>(ordinal) - 3, static_cast<int32_t>(i) * 5 - 7,
                                     static_cast<int32_t>(pattern) - 128}},
                                   (pattern + ordinal + i) % 3 == 0});
            }
            return records;
        });
        SCOPED_TRACE(testing::Message() << "Nonempty cache refresh case " << cases);
        EXPECT_EQ(visited, expectedQueries);
        EXPECT_EQ(cache.preserveHorizontalMotion, bool(result[9]));
        EXPECT_EQ(cache.shapes.size(), outputCount);
        EXPECT_EQ(cache.blocks.size(), outputCount);
        for (int axis = 0; axis < 3; ++axis)
            EXPECT_EQ(std::bit_cast<uint32_t>(search.movement[axis]), result[axis]);
        for (int axis = 0; axis < 6; ++axis)
            EXPECT_EQ(std::bit_cast<uint32_t>(cache.region[axis]), result[axis + 3]);
        if (cache.shapes.size() == outputCount && cache.blocks.size() == outputCount) {
            for (size_t i = 0; i < outputCount; ++i) {
                for (int axis = 0; axis < 6; ++axis)
                    EXPECT_EQ(std::bit_cast<uint32_t>(cache.shapes[i][axis]), expectedBoxes[i][axis]);
                const auto& actual = cache.blocks[i];
                const auto& expected = expectedBlocks[i];
                EXPECT_EQ(actual.block, expected.block);
                EXPECT_EQ(actual.position, expected.position);
            }
        }
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 256);
    EXPECT_EQ(constructors, 1);
}
