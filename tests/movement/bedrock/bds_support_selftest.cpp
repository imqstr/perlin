#include "world/movement/Support.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

TEST(BedrockSupportingBlock, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_support.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        size_t count;
        ASSERT_TRUE(row >> kind >> std::hex >> count);
        ASSERT_EQ(kind, 'S');
        ASSERT_LE(count, 16);
        auto readBox = [&](CollisionBox& box) {
            for (float& value : box) {
                uint32_t word;
                if (!(row >> word))
                    return false;
                value = std::bit_cast<float>(word);
            }
            return true;
        };
        CollisionBox body;
        ASSERT_TRUE(readBox(body));
        std::vector<CollisionBox> boxes(count);
        std::vector<uint32_t> blocks(count);
        for (size_t i = 0; i < count; ++i) {
            ASSERT_TRUE(readBox(boxes[i]));
            ASSERT_TRUE(row >> blocks[i]);
            ASSERT_LE(blocks[i], count);
        }
        std::array<uint32_t, 10> expected{};
        for (auto& word : expected)
            ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto result = SelectSupportingShape(body, boxes);
        std::array<uint32_t, 10> actual{};
        for (int i = 0; i < 3; ++i)
            actual[i] = std::bit_cast<uint32_t>(result.position[i]);
        actual[3] = result.index ? blocks[*result.index] : 0;
        for (int i = 0; i < 6; ++i)
            actual[i + 4] = std::bit_cast<uint32_t>(result.query[i]);
        for (int i = 0; i < 10; ++i)
            EXPECT_EQ(actual[i], expected[i]) << "Case " << cases << " field " << i;
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 1280);
}
