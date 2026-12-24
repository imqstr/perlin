#include "world/movement/BlockGeometry.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

TEST(BedrockBlockGeometry, CollectsTheSameShapes) {
    std::ifstream input(perlin::test::testData("movement/data/bds_block_geometry.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        uint32_t mode, count, hasQuery;
        ASSERT_TRUE(row >> kind >> std::hex >> mode >> count >> hasQuery);
        ASSERT_EQ(kind, 'G');
        ASSERT_LE(mode, 2);
        ASSERT_LE(count, 32);
        ASSERT_LE(hasQuery, 1);
        std::array<uint32_t, 18> words{};
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        const auto f = [&](int i) {
            return std::bit_cast<float>(words[i]);
        };
        const Float3 offset{f(0), f(1), f(2)};
        const BlockPosition position{std::bit_cast<int32_t>(words[3]), std::bit_cast<int32_t>(words[4]),
                                     std::bit_cast<int32_t>(words[5])};
        const CollisionBox fallback{f(6), f(7), f(8), f(9), f(10), f(11)};
        const CollisionBox query{f(12), f(13), f(14), f(15), f(16), f(17)};
        auto readBox = [&](CollisionBox& box) {
            for (float& value : box) {
                uint32_t word;
                if (!(row >> word))
                    return false;
                value = std::bit_cast<float>(word);
            }
            return true;
        };
        std::vector<CollisionBox> shapes(count), actual;
        for (auto& box : shapes)
            ASSERT_TRUE(readBox(box));
        uint32_t expectedReturn;
        ASSERT_TRUE(row >> expectedReturn >> count);
        ASSERT_LE(expectedReturn, 1);
        ASSERT_LE(count, 32);
        std::vector<CollisionBox> expected(count);
        for (auto& box : expected)
            ASSERT_TRUE(readBox(box));
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto emit = [&](const CollisionBox& box) {
            actual.push_back(box);
        };
        const auto filter = hasQuery ? &query : nullptr;
        const bool returned =
            mode ? CollectBlockComponentShapes(mode == 2, offset, position, shapes, filter, emit)
                 : CollectFallbackBlockShape(fallback, filter, emit);
        SCOPED_TRACE(testing::Message() << "Block geometry case " << cases);
        ASSERT_EQ(actual.size(), expected.size());
        EXPECT_EQ(returned, bool(expectedReturn));
        for (size_t i = 0; i < actual.size() && i < expected.size(); ++i)
            for (int axis = 0; axis < 6; ++axis)
                EXPECT_EQ(std::bit_cast<uint32_t>(actual[i][axis]),
                          std::bit_cast<uint32_t>(expected[i][axis]));

        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 310);
}
