#include "world/movement/MoveFinalization.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockMoveFinalization, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_finalization.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'F');
        std::array<uint32_t, 26> words{};
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        ASSERT_LE(words[0], 2);
        ASSERT_LE(words[1], 1);
        ASSERT_LE(words[2], 31);
        ASSERT_LE(words[25], 31);
        const auto f = [&](int i) {
            return std::bit_cast<float>(words[i]);
        };
        const auto vector = [&](int i) {
            return Float3{f(i), f(i + 1), f(i + 2)};
        };
        const auto old = words[2];
        const auto result =
            FinalizeMove({f(4), f(5), f(6), f(7), f(8), f(9)}, f(3), vector(10), vector(13), vector(16),

                         {bool(old & 1), bool(old & 2), bool(old & 4), bool(old & 8), bool(old & 16),
                          bool(old & 1), bool(old & 1)},
                         words[0] == 2, words[1] != 0);
        const std::array<float, 6> actual{result.position.x, result.position.y, result.position.z,
                                          result.velocity.x, result.velocity.y, result.velocity.z};
        for (int field = 0; field < 6; ++field) {
            const auto got = std::bit_cast<uint32_t>(actual[field]);
            EXPECT_EQ(got, words[19 + field]) << "Case " << cases << ", field " << field;
        }
        const auto& flags = result.flags;
        const uint32_t got = flags.horizontalCollision | (flags.verticalCollision << 1) |
                             (flags.onGround << 2) | (flags.collision << 3) | (flags.collidableMobNear << 4);
        EXPECT_EQ(got, words[25]) << "Case " << cases;
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 1792);
}
