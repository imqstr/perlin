#include "world/movement/VerticalMotion.hpp"
#include "../../support/TestData.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

using namespace perlin::physics::bds;

namespace {
    // Levitation replaces gravity.
    float Rise(float velocity, float& fallDistance, int levitation, std::optional<Gravity> gravity) {
        if (levitation > 0) {
            return LevitateVelocity(velocity, levitation);
        }
        return gravity ? ApplyGravity(velocity, fallDistance, *gravity) : velocity;
    }
}

TEST(BedrockVerticalMotion, MatchesTheServer) {
    std::ifstream input(perlin::test::testData("movement/data/bds_vertical.txt"));
    ASSERT_TRUE(input);
    int gravityCases = 0, pipelineCases = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        char kind;
        row >> kind >> std::hex;
        const int fields = kind == 'G' ? 7 : kind == 'V' ? 9 : 0;
        ASSERT_TRUE(fields);
        std::array<uint32_t, 9> words{};
        for (int i = 0; i < fields; ++i)
            ASSERT_TRUE(row >> words[i]);
        std::string extra;
        ASSERT_FALSE(row >> extra);
        const auto f = [&](int i) {
            return std::bit_cast<float>(words[i]);
        };
        const auto check = [&](uint32_t actual, int expected) {
            EXPECT_EQ(actual, words[expected])
                << "Case " << gravityCases + pipelineCases << " (" << kind << "), field " << expected;
        };
        if (kind == 'G') {
            const GravityFlags flags{words[0] != 0, (words[1] & 1) != 0, (words[1] & 2) != 0,
                                     (words[1] & 4) != 0};
            const auto gravity = GroundGravity(f(3), flags, words[2] != 0);
            check(gravity.has_value(), 4);
            check(gravity ? std::bit_cast<uint32_t>(gravity->acceleration) : 0, 5);
            check(gravity && gravity->resetFallDistance, 6);
            ++gravityCases;
        } else {
            const bool descent = (words[2] & 1) != 0;
            const GravityFlags flags{words[1] != 0, descent, false, descent};
            float fallDistance = 11.25f;
            float velocity;
            switch (words[0]) {
            case 0:
                velocity =
                    Rise(f(6), fallDistance, words[3],
                         (words[2] & 2) != 0 ? std::nullopt : GroundGravity(f(6), flags, words[4] != 0));
                if ((words[2] & 6) == 0)
                    velocity = GroundVerticalDrag(velocity, flags.hasGravity);
                break;
            case 1:
                velocity = Rise(f(6), fallDistance, words[3], PlayerWaterGravity(words[5] != 0));
                break;
            case 2:
                velocity = FlyingVerticalDrag(f(6), fallDistance);
                break;
            default:
                FAIL();
            }
            check(std::bit_cast<uint32_t>(velocity), 7);
            check(std::bit_cast<uint32_t>(fallDistance), 8);
            ++pipelineCases;
        }
    }
    EXPECT_TRUE(input.eof());
    EXPECT_EQ(gravityCases, 288);
    EXPECT_EQ(pipelineCases, 3456);
}
