#include "world/movement/Landing.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <bit>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

TEST(BedrockLanding, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_landing.txt"));
    ASSERT_TRUE(input);
    int cases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        ASSERT_TRUE(row >> kind >> std::hex);
        ASSERT_EQ(kind, 'V');
        std::array<uint32_t, 22> words{};
        for (auto& word : words)
            ASSERT_TRUE(row >> word);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        ASSERT_LE(words[0], 2);
        ASSERT_LE(words[1], 31);
        ASSERT_LE(words[20], 1);
        ASSERT_LE(words[21], 1);
        const auto f = [&](int i) {
            return std::bit_cast<float>(words[i]);
        };
        const auto vector = [&](int i) {
            return Float3{f(i), f(i + 1), f(i + 2)};
        };
        const auto flags = words[1];
        std::optional<Float3> rest;
        if (flags & 16)
            rest = vector(8);
        const auto result = VerticalCollision(vector(5), vector(2), static_cast<LandingSurface>(words[0]),
                                              flags & 1, flags & 2, flags & 4, flags & 8, rest);
        const auto impulse = rest.value_or(Float3{});
        const auto velocity = rest ? ApplyRestitution(result.velocity, *rest) : result.velocity;
        const std::array<float, 6> actual{impulse.x,  impulse.y,  impulse.z,
                                          velocity.x, velocity.y, velocity.z};
        for (int i = 0; i < 6; ++i) {
            const auto got = std::bit_cast<uint32_t>(actual[i]);
            EXPECT_EQ(got, words[11 + i]) << "Case " << cases << " field " << i;
        }
        const auto pos = result.bouncePosition.value_or(BlockPosition{INT32_MAX, INT32_MAX, INT32_MAX});
        for (int i = 0; i < 3; ++i)
            EXPECT_EQ(std::bit_cast<uint32_t>(pos[i]), words[17 + i]);
        EXPECT_EQ(bool(result.bouncePosition), bool(words[20]));
        EXPECT_EQ(bool(rest), bool(words[21]));
        ++cases;
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(cases, 1856);
}
