#include "world/movement/SineTable.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockSprintJump, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bedsim_sprint_jumps.txt"));
    ASSERT_TRUE(input);
    std::string line;
    int cases = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        std::array<uint32_t, 7> words;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'J');
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const float yaw = std::bit_cast<float>(words[0]);
        const auto velocity =
            ApplySprintJump({std::bit_cast<float>(words[1]), 0, std::bit_cast<float>(words[2])}, yaw);
        EXPECT_EQ(JumpSinIndex(yaw), words[3]) << "BDS trace sprint impulse " << cases;
        EXPECT_EQ(JumpCosIndex(yaw), words[4]);
        EXPECT_EQ(std::bit_cast<uint32_t>(velocity.x), words[5]);
        EXPECT_EQ(std::bit_cast<uint32_t>(velocity.z), words[6]);
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 7);
}
