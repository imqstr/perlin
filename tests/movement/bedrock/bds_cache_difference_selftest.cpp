#include "world/movement/CacheDifference.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockCacheDifference, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_cache_difference.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'E');
        auto readBox = [&](CollisionBox& box) {
            for (float& value : box) {
                uint32_t word;
                if (!(row >> word))
                    return false;
                value = std::bit_cast<float>(word);
            }
            return true;
        };
        CollisionBox query, cached;
        uint32_t count;
        ASSERT_TRUE(readBox(query));
        ASSERT_TRUE(readBox(cached));
        ASSERT_TRUE(row >> count);
        ASSERT_LE(count, 32);
        std::vector<CollisionBox> expected(count);
        for (auto& box : expected)
            ASSERT_TRUE(readBox(box));
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto actual = CacheRegionDifference(query, cached);
        SCOPED_TRACE(testing::Message() << "Cache difference case " << cases << " (" << actual.size() << "/"
                                        << expected.size() << " boxes)");
        ASSERT_EQ(actual.size(), expected.size());
        for (size_t i = 0; i < actual.size() && i < expected.size(); ++i)
            for (int axis = 0; axis < 6; ++axis)
                EXPECT_EQ(std::bit_cast<uint32_t>(actual[i][axis]),
                          std::bit_cast<uint32_t>(expected[i][axis]));

        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 569);
}
