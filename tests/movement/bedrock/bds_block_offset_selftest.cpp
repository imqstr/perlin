#include "world/movement/BlockOffset.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockBlockOffset, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_block_offset.txt"));
    ASSERT_TRUE(input);
    int seeds = 0, offsets = 0, descriptions = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_FALSE(kind != 'R' && kind != 'O' && kind != 'D');
        if (kind == 'D') {
            uint32_t enabled;
            ASSERT_TRUE(row >> enabled);
            ASSERT_LE(enabled, 1);
            std::array<BlockOffsetAxis, 3> description;
            for (auto& axis : description) {
                uint32_t low, high;
                ASSERT_TRUE(row >> low >> high >> axis.steps);
                axis.minimum = std::bit_cast<float>(low);
                axis.maximum = std::bit_cast<float>(high);
            }
            if (enabled) {
                const auto component = BlockOffsetFromDescription(description);
                for (const auto& axis : component.axes) {
                    uint32_t low, high, steps;
                    ASSERT_TRUE(row >> low >> high >> steps);
                    EXPECT_EQ(std::bit_cast<uint32_t>(axis.minimum), low);
                    EXPECT_EQ(std::bit_cast<uint32_t>(axis.maximum), high);
                    EXPECT_EQ(axis.steps, steps);
                }
            }
            std::string extra;
            ASSERT_FALSE(row >> extra);
            ++descriptions;
            continue;
        }
        BlockPosition position;
        for (auto& value : position) {
            uint32_t word;
            ASSERT_TRUE(row >> word);
            value = std::bit_cast<int32_t>(word);
        }
        if (kind == 'R') {
            std::array<uint32_t, 4> expected{};
            for (auto& word : expected)
                ASSERT_TRUE(row >> word);
            const auto state = SeedPositionRandom(position);
            const std::array<uint32_t, 4> actual{
                static_cast<uint32_t>(state.first), static_cast<uint32_t>(state.first >> 32),
                static_cast<uint32_t>(state.second), static_cast<uint32_t>(state.second >> 32)};
            EXPECT_EQ(actual, expected) << "Position seed " << seeds;
            ++seeds;
        } else {
            BlockRandomOffset component;
            for (auto& axis : component.axes) {
                uint32_t low, high;
                ASSERT_TRUE(row >> low >> high >> axis.steps);
                axis.minimum = std::bit_cast<float>(low);
                axis.maximum = std::bit_cast<float>(high);
            }
            std::array<uint32_t, 3> expected{};
            for (auto& word : expected)
                ASSERT_TRUE(row >> word);
            const auto offset = GenerateBlockOffset(component, position);
            const std::array<uint32_t, 3> actual{std::bit_cast<uint32_t>(offset.x),
                                                 std::bit_cast<uint32_t>(offset.y),
                                                 std::bit_cast<uint32_t>(offset.z)};
            EXPECT_EQ(actual, expected) << "Block offset " << offsets;
            ++offsets;
        }
        std::string extra;
        ASSERT_FALSE(row >> extra);
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(seeds, 137);
    EXPECT_EQ(offsets, 1233);
    EXPECT_EQ(descriptions, 18);
}
