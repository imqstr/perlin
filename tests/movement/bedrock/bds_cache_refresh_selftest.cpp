#include "world/movement/CollisionCache.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockCacheRefresh, ClearsAndQueriesLikeTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_cache_refresh.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'Q');
        std::array<uint32_t, 28> words{};
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        ASSERT_LE(words[16], 1);
        ASSERT_LE(words[26], 1);
        ASSERT_LE(words[27], 32);
        std::vector<std::array<uint32_t, 6>> expected(words[27]), visited;
        for (auto& box : expected)
            for (auto& word : box)
                ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto f = [&](int i) {
            return std::bit_cast<float>(words[i]);
        };
        const auto search = SearchMovement({f(1), f(2), f(3), f(4), f(5), f(6)}, {f(7), f(8), f(9)}, f(0));
        CollisionCache cache;
        cache.region = {f(10), f(11), f(12), f(13), f(14), f(15)};
        cache.preserveHorizontalMotion = words[16] != 0;
        cache.shapes = {{0, 0, 0, 1, 1, 1}, {2, 2, 2, 3, 3, 3}};
        cache.blocks = {{0x123456789ULL, {}}, {0x987654321ULL, {}}};
        const auto oldShapes = cache.shapes;
        RefreshCollisionCache(cache, search.region, [&](const CollisionBox& box) {
            std::array<uint32_t, 6> bits{};
            for (int axis = 0; axis < 6; ++axis)
                bits[axis] = std::bit_cast<uint32_t>(box[axis]);
            visited.push_back(bits);
            return std::vector<CollisionRecord>{};
        });
        SCOPED_TRACE(testing::Message() << "Cache refresh case " << cases);
        EXPECT_EQ(visited, expected);
        EXPECT_EQ(cache.preserveHorizontalMotion, bool(words[26]));
        EXPECT_EQ(cache.shapes, oldShapes);
        ASSERT_EQ(cache.blocks.size(), 2);
        EXPECT_EQ(cache.blocks[0].block, 0x123456789ULL);
        EXPECT_EQ(cache.blocks[1].block, 0x987654321ULL);
        for (int axis = 0; axis < 3; ++axis)
            EXPECT_EQ(std::bit_cast<uint32_t>(search.movement[axis]), words[17 + axis]);
        for (int axis = 0; axis < 6; ++axis)
            EXPECT_EQ(std::bit_cast<uint32_t>(cache.region[axis]), words[20 + axis]);

        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 512);
}
