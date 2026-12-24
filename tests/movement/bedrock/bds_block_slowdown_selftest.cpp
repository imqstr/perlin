#include "world/movement/BlockSlowdown.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

namespace {
    std::array<uint32_t, 3> bits(const Float3& value) {
        return {std::bit_cast<uint32_t>(value.x), std::bit_cast<uint32_t>(value.y),
                std::bit_cast<uint32_t>(value.z)};
    }
}

TEST(BedrockBlockSlowdown, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_block_slowdown.txt"));
    ASSERT_TRUE(input);
    int direct = 0, producer = 0, fall = 0, immunity = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        const int count = kind == 'D' ? 18 : kind == 'P' ? 11 : kind == 'F' ? 3 : kind == 'I' ? 7 : 0;
        ASSERT_TRUE(count);
        std::array<uint32_t, 18> words{};
        for (int i = 0; i < count; ++i)
            ASSERT_TRUE(row >> words[i]);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto f = [&](int i) {
            return std::bit_cast<float>(words[i]);
        };
        SCOPED_TRACE(testing::Message() << "Case " << kind << " " << direct + producer + fall + immunity);
        if (kind == 'D') {
            Float3 multiplier{f(0), f(1), f(2)}, movement{f(3), f(4), f(5)}, velocity{f(6), f(7), f(8)};
            ApplyBlockSlowdown(multiplier, movement, velocity);
            for (int axis = 0; axis < 3; ++axis) {
                EXPECT_EQ(bits(multiplier)[axis], words[axis + 9]);
                EXPECT_EQ(bits(movement)[axis], words[axis + 12]);
                EXPECT_EQ(bits(velocity)[axis], words[axis + 15]);
            }
            ++direct;
        } else if (kind == 'P') {
            ASSERT_LE(words[0], 2);
            ASSERT_GE(words[7], 1);
            ASSERT_LE(words[7], 2);
            std::optional<bool> first;
            if (words[0])
                first = words[0] == 2;
            Float3 multiplier{f(1), f(2), f(3)};
            AccumulateBlockSlowdown(multiplier, {f(4), f(5), f(6)}, first);
            ASSERT_TRUE(first);
            EXPECT_EQ(static_cast<uint32_t>(*first) + 1, words[7]);
            for (int axis = 0; axis < 3; ++axis)
                EXPECT_EQ(bits(multiplier)[axis], words[axis + 8]);
            ++producer;
        } else if (kind == 'I') {
            Float3 multiplier{f(1), f(2), f(3)};
            std::optional<bool> first;
            ApplyPlayerSlowdownImmunity(multiplier, first, words[0] & 1, words[0] & 4);
            for (int axis = 0; axis < 3; ++axis)
                EXPECT_EQ(bits(multiplier)[axis], words[axis + 4]);
            ++immunity;
        } else {
            ASSERT_LE(words[0], 255);
            float distance = f(1);
            AdjustSlowdownFallDistance(words[0] != 0, distance);
            EXPECT_EQ(std::bit_cast<uint32_t>(distance), words[2]);
            ++fall;
        }
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(direct, 1024);
    EXPECT_EQ(producer, 768);
    EXPECT_EQ(fall, 256);
    EXPECT_EQ(immunity, 256);
}
