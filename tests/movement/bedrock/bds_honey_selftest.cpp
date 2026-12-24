#include "world/movement/Honey.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics::bds;

TEST(BedrockHoney, SlidesLikeTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_honey.txt"));
    ASSERT_TRUE(input);
    std::string line;
    int cases = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        std::array<uint32_t, 9> words;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'H');
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        ASSERT_LE(words[8], 4);
        std::vector<BlockPosition> contacts(words[8]);
        for (auto& position : contacts)
            for (auto& value : position) {
                uint32_t word;
                ASSERT_TRUE(row >> word);
                value = std::bit_cast<int32_t>(word);
            }
        std::array<uint32_t, 4> expected;
        for (auto& word : expected)
            ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto f = [&](int i) {
            return std::bit_cast<float>(words[i]);
        };
        float fall = f(7);
        const auto result = HoneyContacts({f(0), f(1), f(2)}, {f(3), f(4), f(5)}, f(6), contacts, fall);
        const std::array actual{std::bit_cast<uint32_t>(result.x), std::bit_cast<uint32_t>(result.y),
                                std::bit_cast<uint32_t>(result.z), std::bit_cast<uint32_t>(fall)};
        EXPECT_EQ(actual, expected) << "BDS honey case " << cases;
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 640);
}
